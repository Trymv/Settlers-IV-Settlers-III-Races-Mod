#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Picture numbers from here on are the symbols of the custom races; the game's menus have far fewer pictures.
constexpr int kFirstRaceSymbolNumber = 20000;

struct RaceMenuCallbacks {
    // Called for every player when a game starts, in the order of their numbers.
    void (*onPlayerAdded)(int playerNumber, int customRace);
    // Called after the players were added, and before the game reads or writes the file.
    void (*onSaveLoading)(const std::wstring& savePath);
    void (*onSaveWriting)(const std::wstring& savePath);
};

bool isRaceMenuCodeSupported(uint8_t* gameImageBase);
// The base race of every custom race, in the order in which the menu offers them.
bool installRaceMenuHooks(uint8_t* gameImageBase, const std::vector<int>& customBaseRaces,
                          const RaceMenuCallbacks& menuCallbacks);
