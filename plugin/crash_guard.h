#pragma once
#include <cstdint>

// Two crashes of the game itself, which also happen without custom races.
bool isCrashGuardSupported(const uint8_t* gameImageBase);
bool installCrashGuard(uint8_t* gameImageBase);
