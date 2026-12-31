#include "Hotspot.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.WiFiDirect.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Credentials.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <vector>

using namespace winrt::Windows::Devices::WiFiDirect;

namespace
{
constexpr wchar_t NetworkName[] = L"InputHop";
constexpr std::chrono::seconds CheckInterval{10};

// The connection lasts as long as the WiFiDirectDevice object lives.
struct Clients
{
    std::mutex mutex;
    std::vector<WiFiDirectDevice> devices;
};

winrt::fire_and_forget Accept(WiFiDirectConnectionRequest request, std::shared_ptr<Clients> clients)
{
    try
    {
        const WiFiDirectDevice device = co_await WiFiDirectDevice::FromIdAsync(request.DeviceInformation().Id());
        if (!device) co_return;
        std::scoped_lock lock(clients->mutex);
        std::erase_if(clients->devices,
                      [](const WiFiDirectDevice& d) { return d.ConnectionStatus() == WiFiDirectConnectionStatus::Disconnected; });
        clients->devices.push_back(device);
    }
    catch (const winrt::hresult_error&)
    {
        // The second computer changed its mind or disconnected: it will try again by itself.
    }
}

class AccessPoint
{
public:
    explicit AccessPoint(const std::wstring& password)
    {
        m_listener.ConnectionRequested([clients = m_clients](const auto&, const auto& args)
                                       { Accept(args.GetConnectionRequest(), clients); });
        m_publisher.StatusChanged([error = m_error](const auto&, const auto& args) { *error = args.Error(); });

        const auto advertisement = m_publisher.Advertisement();
        advertisement.IsAutonomousGroupOwnerEnabled(true);
        const auto legacy = advertisement.LegacySettings(); // Appears as a normal Wi-Fi network with a password.
        legacy.IsEnabled(true);
        legacy.Ssid(NetworkName);
        const winrt::Windows::Security::Credentials::PasswordCredential credential;
        credential.Password(password);
        legacy.Passphrase(credential);
        m_publisher.Start();
    }

    ~AccessPoint()
    {
        try
        {
            m_publisher.Stop();
        }
        catch (const winrt::hresult_error&)
        {
        }
    }

    AccessPoint(const AccessPoint&) = delete;
    AccessPoint& operator=(const AccessPoint&) = delete;

    [[nodiscard]] bool Starting() const { return m_publisher.Status() == WiFiDirectAdvertisementPublisherStatus::Created; }
    [[nodiscard]] bool Started() const { return m_publisher.Status() == WiFiDirectAdvertisementPublisherStatus::Started; }
    [[nodiscard]] WiFiDirectError Error() const { return *m_error; }

private:
    std::shared_ptr<Clients> m_clients = std::make_shared<Clients>();
    std::shared_ptr<std::atomic<WiFiDirectError>> m_error =
        std::make_shared<std::atomic<WiFiDirectError>>(WiFiDirectError::Success);
    WiFiDirectConnectionListener m_listener;
    WiFiDirectAdvertisementPublisher m_publisher;
};

// The access point adapter is a Wi-Fi adapter that is up and has no gateway.
std::wstring FindAddress()
{
    ULONG size = 64 * 1024;
    std::vector<uint8_t> buf(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, list, &size) != NO_ERROR) return {};
    for (const auto* a = list; a; a = a->Next)
    {
        if (a->IfType != IF_TYPE_IEEE80211 || a->OperStatus != IfOperStatusUp || a->FirstGatewayAddress) continue;
        for (const auto* u = a->FirstUnicastAddress; u; u = u->Next)
        {
            const in_addr& ip = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr;
            if (ntohl(ip.s_addr) >> 16 == 0xA9FE) continue; // Temporary address, the real one is not assigned yet.
            wchar_t text[INET_ADDRSTRLEN]{};
            InetNtopW(AF_INET, &ip, text, INET_ADDRSTRLEN);
            return text;
        }
    }
    return {};
}
}

Hotspot::~Hotspot()
{
    if (!m_thread.joinable()) return;
    {
        std::scoped_lock lock(m_mutex);
        m_quit = true;
    }
    m_signal.notify_all();
    m_thread.join();
}

void Hotspot::Set(const std::wstring& password)
{
    {
        std::scoped_lock lock(m_mutex);
        m_password = password;
    }
    m_signal.notify_all();
    if (!password.empty() && !m_thread.joinable()) m_thread = std::thread([this] { ThreadMain(); });
}

bool Hotspot::IsOwnAddress(in_addr address)
{
    wchar_t text[INET_ADDRSTRLEN]{};
    return InetNtopW(AF_INET, &address, text, INET_ADDRSTRLEN) && FindAddress() == text;
}

std::wstring Hotspot::Text()
{
    std::scoped_lock lock(m_mutex);
    return m_text;
}

void Hotspot::SetText(const std::wstring& text)
{
    {
        std::scoped_lock lock(m_mutex);
        if (m_text == text) return;
        m_text = text;
    }
    m_onChange();
}

void Hotspot::ThreadMain()
{
    winrt::init_apartment();
    std::unique_ptr<AccessPoint> accessPoint;
    std::wstring password; // The one accessPoint is running with.
    std::unique_lock lock(m_mutex);
    while (!m_quit)
    {
        const std::wstring wanted = m_password;
        const auto changed = [&] { return m_password != wanted || m_quit; };
        auto nextCheck = CheckInterval;
        lock.unlock();
        try
        {
            // The access point may have turned off by itself, for example after sleep.
            if (wanted != password || (accessPoint && !accessPoint->Starting() && !accessPoint->Started())) accessPoint.reset();
            password = wanted;

            if (wanted.empty())
            {
                SetText(L"");
            }
            else if (!accessPoint)
            {
                SetText(L"Turning on Wi-Fi...");
                accessPoint = std::make_unique<AccessPoint>(wanted);
                for (int i = 0; accessPoint->Starting() && i < 40; ++i) Sleep(100);
                if (accessPoint->Started()) nextCheck = std::chrono::seconds(1);
                else if (accessPoint->Error() == WiFiDirectError::RadioNotAvailable)
                    SetText(L"Wi-Fi is off, or this computer has no Wi-Fi adapter.");
                else SetText(L"Windows did not allow the access point to start. Trying again...");
            }
            else if (accessPoint->Started())
            {
                // The address does not appear immediately after the start.
                const std::wstring address = FindAddress();
                if (address.empty()) nextCheck = std::chrono::seconds(1);
                SetText(std::wstring(L"Network: ") + NetworkName + L"   Password: " + wanted
                        + L"\r\nThis computer's address on it: " + (address.empty() ? L"..." : address));
            }
        }
        catch (const winrt::hresult_error& e)
        {
            accessPoint.reset();
            SetText(L"Access point did not start: " + std::wstring(e.message()));
        }
        lock.lock();
        if (wanted.empty()) m_signal.wait(lock, changed);
        else m_signal.wait_for(lock, nextCheck, changed);
    }
}
