#pragma once
#include <cstdint>
#include <string>

// Reads CustomRaces.ini, loads the chosen race packs and hooks the game.
bool startCustomRaces(uint8_t* gameImageBase, const std::wstring& racesDirectory);
