#pragma once
#include <cstdint>

// Computer players with a big army build three big towers side by side and fill them with soldiers.
bool isDefenceCodeSupported(const uint8_t* gameImageBase);
bool installDefenceHook(uint8_t* gameImageBase);
