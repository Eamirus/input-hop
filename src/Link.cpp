#include "Link.h"

#include <ws2tcpip.h>
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <thread>

#include "Net.h"

namespace
{
constexpr size_t FrameSize = sizeof(Msg) + CipherStream::TagSize;
constexpr char Magic[3] = {'M', 'B', 'R'};
// Raise it when an older InputHop cannot work with this one, here and in Link.swift. See docs/ADR/001_ProtocolVersion.md.
constexpr char ProtocolVersion = '2';
constexpr DWORD DeadPeerTimeoutMs = 3500;
constexpr DWORD MinSendIntervalMs = 4;
constexpr std::chrono::milliseconds PingInterval{100};

// Wraps around every 71 minutes, so it is only good for differences.
uint32_t NowUs()
{
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

// Not encrypted. Its layout must never change: this is how any two versions recognize each other.
struct Greeting
{
    char magic[3];
    char version;
    uint8_t nonce[16];
};
static_assert(sizeof(Greeting) == 20, "wire format");

bool RecvAll(SOCKET s, void* data, size_t size)
{
    auto* p = static_cast<char*>(data);
    while (size)
    {
        const int n = recv(s, p, static_cast<int>(size), 0);
        if (n <= 0) return false;
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

bool DeriveSessionKey(const Key256& master, const char* label, const Greeting& host, const Greeting& guest, Key256& out)
{
    std::string input(label);
    input.append(reinterpret_cast<const char*>(host.nonce), sizeof(host.nonce));
    input.append(reinterpret_cast<const char*>(guest.nonce), sizeof(guest.nonce));
    return HmacSha256(master.data(), master.size(), input.data(), input.size(), out);
}
}

bool Link::Handshake(const Key256& master, bool isHost, CipherStream& tx, CipherStream& rx, LinkResult& failure)
{
    failure = LinkResult::HandshakeFailed;
    Greeting mine{}, theirs{};
    std::memcpy(mine.magic, Magic, sizeof(Magic));
    mine.version = ProtocolVersion;
    if (!RandomBytes(mine.nonce, sizeof(mine.nonce))) return false;
    if (!SendAll(m_socket, &mine, sizeof(mine)) || !RecvAll(m_socket, &theirs, sizeof(theirs))) return false;
    if (std::memcmp(theirs.magic, Magic, sizeof(Magic)) != 0) return false;
    if (theirs.version != ProtocolVersion)
    {
        failure = LinkResult::WrongVersion;
        return false;
    }

    const Greeting& host = isHost ? mine : theirs;
    const Greeting& guest = isHost ? theirs : mine;
    Key256 hostToGuest, guestToHost;
    if (!DeriveSessionKey(master, "host->guest", host, guest, hostToGuest)) return false;
    if (!DeriveSessionKey(master, "guest->host", host, guest, guestToHost)) return false;
    if (!tx.Init(isHost ? hostToGuest : guestToHost) || !rx.Init(isHost ? guestToHost : hostToGuest)) return false;

    // Both sides prove that they know the code: a Hello made with another code does not decrypt.
    Msg hello;
    hello.type = MsgType::Hello;
    uint8_t frame[FrameSize];
    if (!SendMessages(tx, {hello}) || !RecvAll(m_socket, frame, sizeof(frame))) return false;

    Msg reply;
    if (rx.Open(frame, sizeof(Msg), reinterpret_cast<uint8_t*>(&reply)) && reply.type == MsgType::Hello) return true;
    failure = LinkResult::WrongCode;
    return false;
}

LinkResult Link::Run(SOCKET socket, const Key256& master, bool isHost, const std::function<void()>& onReady,
                     const std::function<void(const Msg&)>& onMessage)
{
    const BOOL noDelay = TRUE;
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&DeadPeerTimeoutMs), sizeof(DWORD));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&DeadPeerTimeoutMs), sizeof(DWORD));
    {
        std::scoped_lock lock(m_socketMutex);
        m_socket = socket;
    }

    LinkResult result = LinkResult::HandshakeFailed;
    CipherStream tx, rx;
    if (Handshake(master, isHost, tx, rx, result))
    {
        {
            std::scoped_lock lock(m_queueMutex);
            m_queue.clear();
            m_open = true;
        }
        TakePing();
        std::thread sender([&] { SendLoop(tx); });
        onReady();

        uint8_t frame[FrameSize];
        Msg msg;
        while (RecvAll(socket, frame, sizeof(frame)) && rx.Open(frame, sizeof(Msg), reinterpret_cast<uint8_t*>(&msg)))
        {
            if (msg.type == MsgType::Ping)
            {
                // Time of receipt; SendLoop replaces it with the waiting time.
                msg.type = MsgType::Pong;
                msg.y = static_cast<int32_t>(NowUs());
                Post(msg);
            }
            else if (msg.type == MsgType::Pong)
            {
                RecordPing(NowUs() - static_cast<uint32_t>(msg.x) - static_cast<uint32_t>(msg.y));
            }
            else
            {
                onMessage(msg);
            }
        }

        {
            std::scoped_lock lock(m_queueMutex);
            m_open = false;
        }
        m_queueSignal.notify_all();
        shutdown(socket, SD_BOTH);
        sender.join();
        result = LinkResult::Disconnected;
    }

    {
        std::scoped_lock lock(m_socketMutex);
        m_socket = INVALID_SOCKET;
    }
    closesocket(socket);
    return result;
}

void Link::Interrupt()
{
    std::scoped_lock lock(m_socketMutex);
    if (m_socket != INVALID_SOCKET) shutdown(m_socket, SD_BOTH);
}

void Link::Post(const Msg& msg)
{
    {
        std::scoped_lock lock(m_queueMutex);
        if (!m_open) return;
        if (msg.type == MsgType::Move && !m_queue.empty() && m_queue.back().type == MsgType::Move)
        {
            m_queue.back().x += msg.x;
            m_queue.back().y += msg.y;
        }
        else
        {
            m_queue.push_back(msg);
        }
    }
    m_queueSignal.notify_one();
}

void Link::RecordPing(uint32_t rttUs)
{
    std::scoped_lock lock(m_pingMutex);
    ++m_pingCount;
    m_pingLast = rttUs;
    m_pingSum += rttUs;
    m_pingMax = std::max(m_pingMax, rttUs);
}

PingStats Link::TakePing()
{
    std::scoped_lock lock(m_pingMutex);
    PingStats stats;
    if (m_pingCount) stats = {m_pingCount, m_pingLast, static_cast<uint32_t>(m_pingSum / m_pingCount), m_pingMax};
    m_pingCount = m_pingLast = m_pingMax = 0;
    m_pingSum = 0;
    return stats;
}

// A 1000-8000 Hz mouse would flood Wi-Fi with packets, so movements within MinSendIntervalMs are merged.
void Link::SendLoop(CipherStream& tx)
{
    std::vector<Msg> batch;
    auto nextPing = std::chrono::steady_clock::now();
    for (;;)
    {
        batch.clear();
        {
            std::unique_lock lock(m_queueMutex);
            m_queueSignal.wait_until(lock, nextPing, [&] { return !m_open || !m_queue.empty(); });
            if (!m_open) return;
            batch.swap(m_queue);
        }

        bool hasInput = false;
        for (Msg& msg : batch)
        {
            if (msg.type == MsgType::Pong) msg.y = static_cast<int32_t>(NowUs() - static_cast<uint32_t>(msg.y));
            else hasInput = true;
        }
        // The Ping also tells the other side that the link is alive.
        if (const auto now = std::chrono::steady_clock::now(); now >= nextPing)
        {
            Msg ping;
            ping.x = static_cast<int32_t>(NowUs());
            batch.push_back(ping);
            nextPing = now + PingInterval;
        }
        if (batch.empty()) continue;

        if (!SendMessages(tx, batch))
        {
            Interrupt();
            return;
        }
        // Service messages must not delay the movement that comes right after them.
        if (hasInput) Sleep(MinSendIntervalMs);
    }
}

bool Link::SendMessages(CipherStream& tx, const std::vector<Msg>& messages) const
{
    std::vector<uint8_t> wire(messages.size() * FrameSize);
    for (size_t i = 0; i < messages.size(); ++i)
    {
        if (!tx.Seal(reinterpret_cast<const uint8_t*>(&messages[i]), sizeof(Msg), &wire[i * FrameSize])) return false;
    }
    return SendAll(m_socket, wire.data(), wire.size());
}
