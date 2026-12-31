#include "Net.h"

#include <gtest/gtest.h>

#include "Loopback.h"

namespace
{
in_addr Ip(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    in_addr out{};
    out.s_addr = htonl(static_cast<uint32_t>(a) << 24 | static_cast<uint32_t>(b) << 16 | static_cast<uint32_t>(c) << 8 | d);
    return out;
}

TEST(IsLocalNetwork, AcceptsPrivateAddresses)
{
    for (const in_addr& ip : {Ip(10, 0, 0, 1), Ip(10, 255, 255, 255), Ip(127, 0, 0, 1), Ip(172, 16, 0, 0), Ip(172, 31, 255, 255),
                              Ip(192, 168, 137, 1), Ip(169, 254, 1, 1)})
        EXPECT_TRUE(IsLocalNetwork(ip)) << std::hex << ntohl(ip.s_addr);
}

TEST(IsLocalNetwork, RefusesTheInternet)
{
    for (const in_addr& ip : {Ip(8, 8, 8, 8), Ip(9, 255, 255, 255), Ip(11, 0, 0, 0), Ip(172, 15, 255, 255), Ip(172, 32, 0, 0),
                              Ip(192, 167, 255, 255), Ip(192, 169, 0, 0), Ip(169, 253, 0, 0), Ip(0, 0, 0, 0)})
        EXPECT_FALSE(IsLocalNetwork(ip)) << std::hex << ntohl(ip.s_addr);
}

using NetTest = LoopbackTest;

TEST_F(NetTest, WaitReadableSeesDataAndClose)
{
    SOCKET a = INVALID_SOCKET, b = INVALID_SOCKET;
    ASSERT_NO_FATAL_FAILURE(MakePair(a, b));
    EXPECT_FALSE(WaitReadable(b, 10));
    EXPECT_TRUE(SendAll(a, "x", 1));
    EXPECT_TRUE(WaitReadable(b, 1000));
    char c = 0;
    EXPECT_EQ(recv(b, &c, 1, 0), 1);
    EXPECT_EQ(c, 'x');
    closesocket(a);
    EXPECT_TRUE(WaitReadable(b, 1000));
    closesocket(b);
}

TEST_F(NetTest, ConnectStopsWhenAsked)
{
    const sockaddr_in addr = Address(9);
    const std::atomic<bool> stop{true};
    EXPECT_EQ(ConnectWithTimeout(reinterpret_cast<const sockaddr*>(&addr), sizeof(addr), 60'000, stop), INVALID_SOCKET);
}
}
