#pragma once
#include <cstdint>

struct PictureAndPalette {
    const uint8_t* image;
    const uint16_t* palette;
};

struct ViewCallbacks {
    // Called with the building picture that follows the mouse while the player chooses a place.
    void (*onPlacementPreview)(int playerNumber, PictureAndPalette& picture);
    // Called with a picture of the menus, taken from the interface graphics file with the given number.
    void (*onInterfacePicture)(int playerNumber, int graphicsFile, int pictureIndex, PictureAndPalette& picture);
    // Called with the symbol of a game race, to be replaced by the symbol of the custom race with this number.
    void (*onRaceSymbol)(int customRace, PictureAndPalette& picture);
};

bool isViewCodeSupported(uint8_t* gameImageBase);
bool installViewHooks(uint8_t* gameImageBase, const ViewCallbacks& viewCallbacks);
