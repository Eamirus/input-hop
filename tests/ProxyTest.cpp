#include "Proxy.h"

#include <windows.h>
#include <gtest/gtest.h>

#include <string>

#include "Loopback.h"
#include "ProxyRequest.h"

namespace
{
TEST(ProxyRequest, Connect)
{
    ProxyRequest r;
    ASSERT_TRUE(ParseProxyRequest("CONNECT example.com:8443 HTTP/1.1\r\nHost: example.com\r\n\r\n", r));
    EXPECT_EQ(r.method, "CONNECT");
    EXPECT_EQ(r.host, "example.com");
    EXPECT_EQ(r.port, "8443");
    EXPECT_EQ(r.forward, "");
}

TEST(ProxyRequest, HostForms)
{
    const struct
    {
        const char *target, *host, *port;
    } cases[] = {{"example.com", "example.com", "443"},
                 {"[::1]:8443", "::1", "8443"},
                 {"[2001:db8::1]", "2001:db8::1", "443"},
                 {"user:secret@example.com:444", "example.com", "444"}};
    for (const auto& c : cases)
    {
        ProxyRequest r;
        ASSERT_TRUE(ParseProxyRequest("CONNECT " + std::string(c.target) + " HTTP/1.1\r\n\r\n", r)) << c.target;
        EXPECT_EQ(r.host, c.host);
        EXPECT_EQ(r.port, c.port);
    }
}

TEST(ProxyRequest, PlainHttpIsRewrittenForTheServer)
{
    ProxyRequest r;
    ASSERT_TRUE(ParseProxyRequest("GET http://example.com:8080/a?b=c HTTP/1.1\r\n"
                                  "Host: example.com:8080\r\n"
                                  "proxy-authorization: Basic c2VjcmV0\r\n"
                                  "Proxy-Connection: keep-alive\r\n"
                                  "CONNECTION: keep-alive\r\n"
                                  "Keep-Alive: timeout=5\r\n"
                                  "Accept: */*\r\n\r\n",
                                  r));
    EXPECT_EQ(r.host, "example.com");
    EXPECT_EQ(r.port, "8080");
    EXPECT_EQ(r.forward, "GET /a?b=c HTTP/1.1\r\nConnection: close\r\nHost: example.com:8080\r\nAccept: */*\r\n\r\n");
}

TEST(ProxyRequest, AddsAMissingPath)
{
    ProxyRequest r;
    ASSERT_TRUE(ParseProxyRequest("GET HTTP://example.com HTTP/1.1\r\n\r\n", r));
    EXPECT_EQ(r.port, "80");
    EXPECT_EQ(r.forward, "GET / HTTP/1.1\r\nConnection: close\r\n\r\n");
    ASSERT_TRUE(ParseProxyRequest("GET http://example.com?q=1 HTTP/1.1\r\n\r\n", r));
    EXPECT_EQ(r.forward, "GET /?q=1 HTTP/1.1\r\nConnection: close\r\n\r\n");
}

TEST(ProxyRequest, BadRequestsAreRefused)
{
    for (const char* line :
         {"", "GET", "GET ", "GET HTTP/1.1", "GET / HTTP/1.1", "GET http:// HTTP/1.1", "GET ftp://example.com/ HTTP/1.1",
          "GET https://example.com/ HTTP/1.1", "CONNECT :443 HTTP/1.1", "CONNECT example.com: HTTP/1.1",
          "CONNECT example.com:http HTTP/1.1", "CONNECT example.com:-1 HTTP/1.1"})
    {
        ProxyRequest r;
        EXPECT_FALSE(ParseProxyRequest(std::string(line) + "\r\n\r\n", r)) << line;
    }
}

class ProxyTest : public LoopbackTest
{
protected:
    void SetUp() override { ASSERT_TRUE(Start()); }

    bool Start() { return proxy.Start(Address(0, OwnAddress()).sin_addr); }

    // 127.x.y.1: the port is fixed, and ctest runs several tests at once, each in its own process.
    static uint32_t OwnAddress() { return 127U << 24 | (GetCurrentProcessId() & 0xFFFF) << 8 | 1; }

    static std::string Ask(const std::string& request)
    {
        const SOCKET s = Connect(Proxy::Port, OwnAddress());
        EXPECT_NE(s, INVALID_SOCKET);
        constexpr DWORD TimeoutMs = 3000; // An open tunnel would stay silent forever.
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&TimeoutMs), sizeof(TimeoutMs));
        EXPECT_TRUE(SendAll(s, request.data(), request.size()));
        std::string answer;
        char buf[512];
        for (int n; (n = recv(s, buf, sizeof(buf), 0)) > 0;) answer.append(buf, static_cast<size_t>(n));
        closesocket(s);
        return answer.substr(0, answer.find("\r\n"));
    }

    Proxy proxy;
};

TEST_F(ProxyTest, AnswersABadRequest) { EXPECT_EQ(Ask("nonsense\r\n\r\n"), "HTTP/1.1 400 Bad Request"); }

TEST_F(ProxyTest, DoesNotOpenThisComputer)
{
    uint16_t port = 0;
    const SOCKET listener = Listen(port);
    EXPECT_EQ(Ask("CONNECT 127.0.0.1:" + std::to_string(port) + " HTTP/1.1\r\n\r\n"), "HTTP/1.1 502 Bad Gateway");
    closesocket(listener);
}

TEST_F(ProxyTest, StartsAgain)
{
    ASSERT_TRUE(Start());
    EXPECT_EQ(Ask("nonsense\r\n\r\n"), "HTTP/1.1 400 Bad Request");
}
}
