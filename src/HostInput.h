#pragma once
#include "Link.h"

// Компьютер с мышью: перехватывает её и клавиатуру и, когда курсор ушёл за край, отправляет ввод второму.
namespace HostInput
{
bool Start(Link& link, Side side);
void Stop();
void OnGuestLeave(int32_t ratio);
}
