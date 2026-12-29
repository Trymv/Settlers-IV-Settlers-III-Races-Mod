#pragma once
#include <cstdint>

#include "code_patch.h"

constexpr uintptr_t kLocalPlayerAddress = 0xE9482C;

// The number of the player at this computer.
inline int getLocalPlayer(const uint8_t* gameImageBase) {
    return readField<int32_t>(gameImageBase, kLocalPlayerAddress);
}
