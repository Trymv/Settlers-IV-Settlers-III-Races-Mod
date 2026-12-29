#pragma once
#include <cstdint>

#include "race_pack.h"

struct BuildingRulesCallbacks {
    // What a building costs the player, or null for the normal price.
    const BuildingCost* (*findCost)(int playerNumber, int building);
    // Whether the player builds and plants on desert like the Maya.
    bool (*isDesertRace)(int playerNumber);
};

// Prices, building sites and trees of custom races.
bool isBuildingRulesCodeSupported(const uint8_t* gameImageBase);
bool installBuildingRulesHooks(uint8_t* gameImageBase, const BuildingRulesCallbacks& rulesCallbacks);
