#pragma once
#include "Link.h"

// Computer with the mouse: captures the mouse and keyboard and sends the input to the second one while the cursor is past the edge.
namespace HostInput
{
bool Start(Link& link, Side side);
void Stop();
void OnGuestLeave(int32_t ratio);
}
