#pragma once
#include <cstddef>
#include <cstdint>

#include "race_pack.h"

constexpr int kBuildingLayerCount = 10;
constexpr int kMaxSettlersInPicture = 21;

struct SettlerInPicture {
    const uint8_t* image;
    const uint16_t* palette;
    PicturePosition position;
};

// Leading part of the game's picture record for one map object.
struct GameObjectPicture {
    const uint8_t* mainImage;
    const uint16_t* palette;
    uint8_t unknown08[0x10];
    PicturePosition flagPosition;
    const uint8_t* layers[kBuildingLayerCount];
    uint8_t unknown48[0x10];
    const uint8_t* constructionImage;
    uint8_t unknown5C[0x6C];
    SettlerInPicture settlers[kMaxSettlersInPicture];
};

static_assert(offsetof(GameObjectPicture, flagPosition) == 0x18);
static_assert(offsetof(GameObjectPicture, layers) == 0x20);
static_assert(offsetof(GameObjectPicture, constructionImage) == 0x58);
static_assert(offsetof(GameObjectPicture, settlers) == 0xC8);

// Start of every picture in the game's graphics files.
struct ImageHeader {
    uint16_t width;
    uint16_t height;
    int16_t left;
    int16_t top;
};

ImageHeader readImageHeader(const uint8_t* image);
// Bytes of a compressed picture with a large header.
size_t getImageSize(const uint8_t* image);
bool hasLargeHeader(const uint8_t* image);
// Whether a compressed picture has a visible pixel, no shadow, at a position relative to its map point.
bool isSolidAt(const uint8_t* image, const PicturePosition& position);
bool isRgb555Palette(const uint16_t* gamePalette);
const ReplacementImage* findReplacementForImage(const uint8_t* image, const RacePack& racePack);
// Piles of goods, which have large or small pictures.
const ReplacementImage* findReplacementForGoods(const uint8_t* image, const RacePack& racePack);
// Settlers and ships; finds nothing for pictures of buildings.
const ReplacementImage* findReplacementForUnit(const uint8_t* image, const RacePack& racePack);
void applyMove(PicturePosition& position, const PositionMove& move);
// The soldiers and workers that the game draws together with their building.
void replaceSettlersInBuilding(GameObjectPicture& picture, const RacePack& racePack);
bool replaceBuildingImages(GameObjectPicture& picture, const RacePack& racePack);
