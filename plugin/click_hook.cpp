#include "click_hook.h"

#include "building_images.h"
#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kFindClickedObjectAddress = 0xED630;
constexpr uintptr_t kFindClickedObjectCallAddresses[] = {0xEB3FA, 0xEB61D};
constexpr uintptr_t kGetScreenPositionAddress = 0x25A2E0;
constexpr uint8_t kGetScreenPositionCode[] = {0x55, 0x8B, 0xEC, 0x8B, 0xC1, 0x0B, 0xC2};
constexpr uintptr_t kZoomAddress = 0xD69274;
constexpr uintptr_t kLocalPlayerAddress = 0xE9482C;
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr uintptr_t kMapSizeAddress = 0x1054138;
constexpr uintptr_t kObjectMapAddress = 0x11630DC;

constexpr size_t kObjectTypeOffset = 0x0A;
constexpr uint8_t kBuildingObjectType = 8;
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;

// Tiles around the mouse that can hold the centre of a building whose picture reaches the mouse.
constexpr int kFirstColumn = -16;
constexpr int kLastColumn = 26;
constexpr int kFirstRow = -12;
constexpr int kLastRow = 32;

using FindClickedObjectFunction = int(__stdcall*)(int tileX, int tileY);

const uint8_t* imageBase = nullptr;
FindDrawnPictureCallback findDrawnPicture = nullptr;
FindClickedObjectFunction originalFindClickedObject = nullptr;

// The game's function takes the tile in ecx and edx, but leaves removing the other arguments to its caller.
PicturePosition getScreenPosition(int tileX, int tileY) {
    const void* function = imageBase + kGetScreenPositionAddress;
    PicturePosition position{};
    int32_t* positionX = &position.x;
    int32_t* positionY = &position.y;
    __asm {
        push positionY
        push positionX
        mov ecx, tileX
        mov edx, tileY
        call function
        add esp, 8
    }
    return position;
}

const void* findOwnBuilding(uint16_t objectNumber) {
    const auto object = objectNumber == 0 ? nullptr
                                          : readField<const void*>(imageBase, kObjectTableAddress + objectNumber * 4);
    const bool isOwnBuilding =
        object != nullptr && readField<uint8_t>(object, kObjectTypeOffset) == kBuildingObjectType &&
        readField<uint8_t>(object, kOwnerAndRaceOffset) >> kOwnerShift ==
            readField<int32_t>(imageBase, kLocalPlayerAddress);
    return isOwnBuilding ? object : nullptr;
}

uint16_t getObjectNumberOnTile(int tileX, int tileY) {
    const auto mapSize = readField<int32_t>(imageBase, kMapSizeAddress);
    const auto objectMap = readField<const uint16_t*>(imageBase, kObjectMapAddress);
    const bool isOnMap = tileX >= 0 && tileY >= 0 && tileX < mapSize && tileY < mapSize;
    return isOnMap && objectMap != nullptr ? objectMap[tileY * mapSize + tileX] : 0;
}

bool isMouseOnPicture(const uint8_t* picture, const PicturePosition& mouse, const PicturePosition& building) {
    const auto zoom = readField<float>(imageBase, kZoomAddress);
    return zoom > 0 && isSolidAt(picture, {static_cast<int32_t>((mouse.x - building.x) / zoom),
                                           static_cast<int32_t>((mouse.y - building.y) / zoom)});
}

bool isBuildingUnderMouse(uint16_t objectNumber, const PicturePosition& mouse, int tileX, int tileY) {
    if (findOwnBuilding(objectNumber) == nullptr) {
        return false;
    }
    const uint8_t* picture = findDrawnPicture(objectNumber);
    return picture != nullptr && isMouseOnPicture(picture, mouse, getScreenPosition(tileX, tileY));
}

int findBuildingInRow(const PicturePosition& mouse, int tileX, int row) {
    for (int column = tileX + kLastColumn; column >= tileX + kFirstColumn; --column) {
        const uint16_t objectNumber = getObjectNumberOnTile(column, row);
        if (objectNumber != 0 && isBuildingUnderMouse(objectNumber, mouse, column, row)) {
            return objectNumber;
        }
    }
    return 0;
}

// Buildings further down the map are drawn in front of the others, so the search starts there.
int findBuildingUnderMouse(int tileX, int tileY) {
    const PicturePosition mouse = getScreenPosition(tileX, tileY);
    int objectNumber = 0;
    for (int row = tileY + kLastRow; row >= tileY + kFirstRow && objectNumber == 0; --row) {
        objectNumber = findBuildingInRow(mouse, tileX, row);
    }
    return objectNumber;
}

// The original takes the building whose centre is nearest, and none at all when a soldier stands closer.
int __stdcall findClickedObjectWithCustomRace(int tileX, int tileY) {
    const int originalNumber = originalFindClickedObject(tileX, tileY);
    const bool isOtherObject = originalNumber > 0 && findOwnBuilding(static_cast<uint16_t>(originalNumber)) == nullptr;
    const int buildingNumber = isOtherObject ? 0 : findBuildingUnderMouse(tileX, tileY);
    return buildingNumber == 0 ? originalNumber : buildingNumber;
}

}  // namespace

bool isClickCodeSupported(const uint8_t* gameImageBase) {
    bool isSupported = hasBytes(gameImageBase + kGetScreenPositionAddress, kGetScreenPositionCode,
                                sizeof(kGetScreenPositionCode));
    for (const uintptr_t callAddress : kFindClickedObjectCallAddresses) {
        isSupported = isSupported && isCallTo(gameImageBase + callAddress, gameImageBase + kFindClickedObjectAddress);
    }
    return isSupported;
}

bool installClickHook(uint8_t* gameImageBase, FindDrawnPictureCallback findPicture) {
    imageBase = gameImageBase;
    findDrawnPicture = findPicture;
    originalFindClickedObject =
        reinterpret_cast<FindClickedObjectFunction>(gameImageBase + kFindClickedObjectAddress);
    bool isInstalled = true;
    for (const uintptr_t callAddress : kFindClickedObjectCallAddresses) {
        isInstalled = redirectCall(gameImageBase + callAddress, &findClickedObjectWithCustomRace) && isInstalled;
    }
    return isInstalled;
}
