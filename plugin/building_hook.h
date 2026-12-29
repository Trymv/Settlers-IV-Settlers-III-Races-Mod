#pragma once
#include <cstdint>

#include "building_images.h"

struct GameBuilding;

struct BuildingKind {
    int playerNumber;
    int race;
    int job;
};

struct BuildingCallbacks {
    // Called before the game looks up a building's picture.
    void (*beforePicture)(const BuildingKind& building);
    // Called after the game has filled in a building's picture.
    void (*onPicture)(int playerNumber, uint16_t objectNumber, GameObjectPicture& picture);
    // The tile of a new building's door relative to the building, or null for the normal door.
    const PicturePosition* (*findDoor)(const BuildingKind& building);
    // Called after the game has chosen where a building's smoke rises.
    void (*onSmoke)(const BuildingKind& building, PicturePosition& position);
    // The place of a worker's step around the building, or null for the normal one.
    const WorkerStep* (*findWorkerStep)(const BuildingKind& building, uint32_t stepCount, uint32_t stepIndex);
};

BuildingKind getBuildingKind(const void* building);
// The building with this object number, or null.
const void* findBuilding(uint16_t objectNumber);
// Column in the lower and row in the upper half.
int32_t getBuildingPosition(const void* building);
PicturePosition getTile(int32_t position);
// The pixel in the middle of a tile, relative to the first tile of the map.
PicturePosition getMapPoint(int32_t position);

bool isBuildingCodeSupported(uint8_t* gameImageBase);
bool installBuildingHooks(uint8_t* gameImageBase, const BuildingCallbacks& buildingCallbacks);
