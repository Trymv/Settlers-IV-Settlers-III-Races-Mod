#pragma once
#include <cstdint>

#include "building_images.h"

// Called after the game has filled in the picture of a settler, soldier, ship or siege engine.
using UnitPictureCallback = void (*)(int playerNumber, GameObjectPicture& picture);

bool isUnitCodeSupported(uint8_t* gameImageBase);
bool installUnitHooks(uint8_t* gameImageBase, UnitPictureCallback unitPictureCallback);
