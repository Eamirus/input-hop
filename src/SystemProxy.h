#pragma once
#include <string>

// Windows proxy setting for the current user, on the second computer.
namespace SystemProxy
{
// Turns on a proxy such as 192.168.137.1:45872. The previous settings are kept in the registry.
void Set(const std::wstring& server);
// Restores what was saved. Does nothing if Set was never called, including in the previous run of the program.
void Restore();
}
