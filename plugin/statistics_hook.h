#pragma once
#include <cstdint>

// Returns the custom race of a player, or kNoCustomRace.
using FindCustomRaceFunction = int (*)(int playerNumber);

bool isStatisticsCodeSupported(uint8_t* gameImageBase);
// Shows the symbols of the custom races on the two statistics pages after a game.
bool installStatisticsHooks(uint8_t* gameImageBase, FindCustomRaceFunction findCustomRace);
