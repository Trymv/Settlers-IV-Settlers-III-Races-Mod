#pragma once
#include <cstdint>

#include "race_pack.h"

// The own spell of a race in one of the eight places of the priest's menu, or null for the original spell.
using FindPriestSpellCallback = const PriestSpell* (*)(int playerNumber, int slot);

bool isPriestSpellCodeSupported(const uint8_t* gameImageBase);

// Gives the priests of custom races spells of their own, made from the spells of all races of the game.
bool installPriestSpellHooks(uint8_t* gameImageBase, FindPriestSpellCallback findPriestSpellCallback);
