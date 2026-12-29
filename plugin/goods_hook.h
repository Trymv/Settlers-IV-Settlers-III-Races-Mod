#pragma once
#include <cstdint>
#include <vector>

#include "building_hook.h"
#include "race_pack.h"

// Picture and place of a pile, as the game hands them to its renderer.
struct GoodsPicture {
    const uint8_t* image;
    const uint16_t* palette;
    PicturePosition position;
};

struct GoodsCallbacks {
    // Called with a pile of goods that is about to be drawn.
    void (*onPicture)(int playerNumber, GoodsPicture& picture);
    // The place of a building's pile, or null for the normal one.
    const PilePlace* (*findPile)(const BuildingKind& building, int good);
    // The buildings that need a share of a good in addition to those of the original race.
    std::vector<GoodsShare> (*findShares)(int playerNumber, int good);
};

// Moves the piles of goods that the game has just put into the picture of a building.
void placePilesInPicture(const void* buildingPicture);
bool isGoodsCodeSupported(const uint8_t* gameImageBase);
bool installGoodsHooks(uint8_t* gameImageBase, const GoodsCallbacks& goodsCallbacks);
