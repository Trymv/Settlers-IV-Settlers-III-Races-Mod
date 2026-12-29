#include "building_images.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace {

constexpr size_t kImageNumberOffset = 10;
constexpr size_t kImageHeaderSize = 12;
constexpr size_t kSmallImageNumberOffset = 4;
// A first word above this can't be a width: the picture has a small header with one byte for each size.
constexpr uint16_t kMaxImageWidth = 860;
// Values up to this one start a run of transparent (0) or shadow (1) pixels; the run length follows.
constexpr uint8_t kShadowRun = 1;
constexpr size_t kRunSize = 2;
// Entry 0 of every game palette is the magenta transparency key.
constexpr uint16_t kMagentaRgb555 = 0x7C1F;

uint16_t getImageNumber(const uint8_t* image) {
    uint16_t imageNumber = 0;
    std::memcpy(&imageNumber, image + kImageNumberOffset, sizeof(imageNumber));
    return imageNumber;
}

uint32_t getLargeOrSmallImageNumber(const uint8_t* image) {
    uint32_t imageNumber = getImageNumber(image);
    if (readImageHeader(image).width > kMaxImageWidth) {
        std::memcpy(&imageNumber, image + kSmallImageNumberOffset, sizeof(imageNumber));
    }
    return imageNumber;
}

void replaceImage(const uint8_t*& image, const RacePack& racePack) {
    const ReplacementImage* replacement = findReplacementForImage(image, racePack);
    if (replacement != nullptr) {
        image = replacement->isHidden() ? nullptr : replacement->data.data();
    }
}

void moveFlagAndSoldiers(GameObjectPicture& picture, const BuildingPlacement& placement) {
    applyMove(picture.flagPosition, placement.flag);
    const size_t soldierCount = std::min(placement.soldiers.size(), std::size(picture.settlers));
    for (size_t i = 0; i < soldierCount; ++i) {
        if (picture.settlers[i].image != nullptr) {
            applyMove(picture.settlers[i].position, placement.soldiers[i]);
        }
    }
}

bool isSolidPixel(const uint8_t* pixels, int wantedPixel) {
    int pixelCount = 0;
    bool isSolid = false;
    bool isEnd = false;
    while (pixelCount <= wantedPixel && !isEnd) {
        isSolid = pixels[0] > kShadowRun;
        const int runLength = isSolid ? 1 : pixels[1];
        // An empty shadow run ends the picture.
        isEnd = !isSolid && pixels[0] == kShadowRun && runLength == 0;
        pixelCount += runLength;
        pixels += isSolid ? 1 : kRunSize;
    }
    return isSolid && !isEnd;
}

}  // namespace

const ReplacementImage* findReplacementForImage(const uint8_t* image, const RacePack& racePack) {
    return image == nullptr ? nullptr : racePack.findReplacement(getImageNumber(image));
}

const ReplacementImage* findReplacementForUnit(const uint8_t* image, const RacePack& racePack) {
    return image == nullptr ? nullptr : racePack.findUnitPicture(getLargeOrSmallImageNumber(image));
}

const ReplacementImage* findReplacementForGoods(const uint8_t* image, const RacePack& racePack) {
    return image == nullptr ? nullptr
                            : racePack.findGoodsPicture(static_cast<uint16_t>(getLargeOrSmallImageNumber(image)));
}

void replaceSettlersInBuilding(GameObjectPicture& picture, const RacePack& racePack) {
    for (auto& settler : picture.settlers) {
        const ReplacementImage* replacement = findReplacementForUnit(settler.image, racePack);
        if (replacement != nullptr) {
            settler.image = replacement->data.data();
            settler.palette = replacement->palette;
        }
    }
}

// The game reuses its picture record, so only untouched original positions may be moved.
void applyMove(PicturePosition& position, const PositionMove& move) {
    if (position == move.original) {
        position = move.replacement;
    }
}

ImageHeader readImageHeader(const uint8_t* image) {
    ImageHeader header{};
    std::memcpy(&header, image, sizeof(header));
    return header;
}

bool hasLargeHeader(const uint8_t* image) {
    return readImageHeader(image).width <= kMaxImageWidth;
}

size_t getImageSize(const uint8_t* image) {
    const uint8_t* pixels = image + kImageHeaderSize;
    while (pixels[0] != kShadowRun || pixels[1] != 0) {
        pixels += pixels[0] > kShadowRun ? 1 : kRunSize;
    }
    return pixels + kRunSize - image;
}

bool isSolidAt(const uint8_t* image, const PicturePosition& position) {
    const ImageHeader header = readImageHeader(image);
    const int column = position.x + header.left;
    const int row = position.y + header.top;
    if (column < 0 || row < 0 || column >= header.width || row >= header.height) {
        return false;
    }
    return isSolidPixel(image + kImageHeaderSize, row * header.width + column);
}

bool isRgb555Palette(const uint16_t* gamePalette) {
    return gamePalette != nullptr && gamePalette[0] == kMagentaRgb555;
}

bool replaceBuildingImages(GameObjectPicture& picture, const RacePack& racePack) {
    const ReplacementImage* mainReplacement = findReplacementForImage(picture.mainImage, racePack);
    if (mainReplacement == nullptr || mainReplacement->isHidden()) {
        return false;
    }
    const BuildingPlacement* placement = racePack.findPlacement(getImageNumber(picture.mainImage));
    if (placement != nullptr) {
        moveFlagAndSoldiers(picture, *placement);
    }
    picture.mainImage = mainReplacement->data.data();
    picture.palette = mainReplacement->palette;
    replaceImage(picture.constructionImage, racePack);
    for (auto& layer : picture.layers) {
        replaceImage(layer, racePack);
    }
    return true;
}
