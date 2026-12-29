#pragma once
#include <cstdint>

// Returns the replacement picture a building was last drawn with, or null when it has none.
using FindDrawnPictureCallback = const uint8_t* (*)(uint16_t objectNumber);

bool isClickCodeSupported(const uint8_t* gameImageBase);
bool installClickHook(uint8_t* gameImageBase, FindDrawnPictureCallback findPicture);
