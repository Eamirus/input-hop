#pragma once
#include <string>
#include <string_view>

// The first request of a program that uses Proxy.
struct ProxyRequest
{
    std::string method, host, port;
    std::string forward; // What to send to the server right after connecting.
};

// header ends with an empty line. Returns false if the request is not valid.
bool ParseProxyRequest(std::string_view header, ProxyRequest& out);
