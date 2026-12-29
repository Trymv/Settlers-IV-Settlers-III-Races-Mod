#pragma once
#include <cstdint>

#include "race_pack.h"

// The spells of a settler type of this player, or null for soldiers that fight as usual.
using FindSpellsCallback = const SoldierSpells* (*)(int playerNumber, int settlerType);

bool isSpellCodeSupported(const uint8_t* gameImageBase);

// Lets medics of custom races fight from a distance; they still have to be next to a soldier to heal him.
bool installSpellHooks(uint8_t* gameImageBase, FindSpellsCallback findSpellsCallback);
