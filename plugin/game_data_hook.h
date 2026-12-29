#pragma once
#include <cstdint>
#include <string>

// Adds content to the files of the GameData folder while the game reads them, so the files stay as they are.
// The callback gets the lower case file name and the file's text, and changes the text.
using GameDataCallback = void (*)(const std::string& fileName, std::string& text);

bool isGameDataCodeSupported(const uint8_t* gameImageBase);
bool installGameDataHook(uint8_t* gameImageBase, GameDataCallback gameDataCallback);

// Puts new entries behind the last one of a race; returns false when the file doesn't have the race.
bool addToRace(std::string& text, const std::string& raceId, const std::string& entries);
