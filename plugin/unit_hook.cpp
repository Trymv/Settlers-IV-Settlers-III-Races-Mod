#include "unit_hook.h"

#include <array>
#include <utility>

#include "code_patch.h"

namespace {

struct UnitClass {
    uintptr_t vtableAddress;
    uintptr_t getGfxInfosAddress;
};

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr UnitClass kUnitClasses[] = {
    {0xC5BF20, 0x1810A0},  // CSettler
    {0xC5C60C, 0x18EC70},  // CFerryShip
    {0xC5C81C, 0x191F20},  // CTransportShip
    {0xC5CC20, 0x1924C0},  // CRomanWarShip
    {0xC5CA10, 0x1924C0},  // CVikingWarShip
    {0xC5CB0C, 0x1924C0},  // CMayaWarShip
    {0xC5C8FC, 0x1924C0},  // CTrojanWarShip
    {0xC59A1C, 0x160C60},  // CRomanCatapult
    {0xC59B20, 0x160C60},  // CVikingCatapult
    {0xC59814, 0x160C60},  // CMayaCatapult
    {0xC59918, 0x160C60},  // CTrojanCatapult
};
constexpr size_t kUnitClassCount = std::size(kUnitClasses);
constexpr size_t kGetGfxInfosVtableOffset = 5 * sizeof(void*);
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;

using GetGfxInfosFunction = GameObjectPicture*(__fastcall*)(void* unit, void*);

uint8_t* imageBase = nullptr;
UnitPictureCallback onUnitPicture = nullptr;

template <size_t classIndex>
GameObjectPicture* __fastcall getGfxInfosOfUnit(void* unit, void* unusedEdx) {
    const auto original =
        reinterpret_cast<GetGfxInfosFunction>(imageBase + kUnitClasses[classIndex].getGfxInfosAddress);
    GameObjectPicture* picture = original(unit, unusedEdx);
    // Invisible settlers have no picture.
    if (picture != nullptr) {
        onUnitPicture(readField<uint8_t>(unit, kOwnerAndRaceOffset) >> kOwnerShift, *picture);
    }
    return picture;
}

template <size_t... classIndexes>
constexpr std::array<GetGfxInfosFunction, sizeof...(classIndexes)> createHooks(std::index_sequence<classIndexes...>) {
    return {&getGfxInfosOfUnit<classIndexes>...};
}

const auto unitHooks = createHooks(std::make_index_sequence<kUnitClassCount>());

uint8_t* getVtableEntry(uint8_t* gameImageBase, const UnitClass& unitClass) {
    return gameImageBase + unitClass.vtableAddress + kGetGfxInfosVtableOffset;
}

}  // namespace

bool isUnitCodeSupported(uint8_t* gameImageBase) {
    bool isSupported = true;
    for (const UnitClass& unitClass : kUnitClasses) {
        const uint8_t* entry = getVtableEntry(gameImageBase, unitClass);
        isSupported = isSupported && isReadable(entry, sizeof(void*)) &&
                      readField<uint8_t*>(entry, 0) == gameImageBase + unitClass.getGfxInfosAddress;
    }
    return isSupported;
}

bool installUnitHooks(uint8_t* gameImageBase, UnitPictureCallback unitPictureCallback) {
    imageBase = gameImageBase;
    onUnitPicture = unitPictureCallback;
    bool isInstalled = true;
    for (size_t i = 0; i < kUnitClassCount; ++i) {
        isInstalled = isInstalled && writeProtected(getVtableEntry(gameImageBase, kUnitClasses[i]), &unitHooks[i],
                                                    sizeof(unitHooks[i]));
    }
    return isInstalled;
}
