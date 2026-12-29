#pragma once
#include <cstdint>

// Repairs a fault of the game itself: without a network connection the start menu always takes the first place for the
// player's own, so changing to another place locked the menu.
bool isLocalSlotCodeSupported(const uint8_t* gameImageBase);
bool installLocalSlotFix(uint8_t* gameImageBase);

// Whether the game has a connection for playing with other computers.
bool isConnected(const uint8_t* gameImageBase);
