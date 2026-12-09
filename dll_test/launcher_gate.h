#pragma once

#include <cstdint>

namespace LauncherGate
{
bool ValidateAndStart();
uint32_t GetRushPermission();
void TerminateSelf();
}
