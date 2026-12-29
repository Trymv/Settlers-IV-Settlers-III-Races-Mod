#pragma once
#include <cstdint>

struct ExtraBuildingCallbacks {
    // The building that the player gets for a button of the building menu.
    int (*chooseBuilding)(int playerNumber, int building);
    // The building of the original race whose pictures and name an extra building uses, or the building itself.
    int (*findReplacedBuilding)(int race, int building);
    // The number of the small picture in the menu that shares out goods, or 0 for the original one.
    int (*findDistributionPicture)(int race, int building);
    // A text of the game in the words of the player's race, or null for the original one.
    const char* (*findText)(int playerNumber, int textNumber);
};

// Buildings that a custom race has in addition to those of its original race, and the names of its things.
bool isExtraBuildingCodeSupported(uint8_t* gameImageBase);
bool installExtraBuildingHooks(uint8_t* gameImageBase, const ExtraBuildingCallbacks& extraBuildingCallbacks);
// The original race has no pictures of an extra building, which would stop the game, so it borrows some.
void sharePictures(int race, int building);
