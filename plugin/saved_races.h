#pragma once
#include <array>
#include <optional>
#include <string>

constexpr int kMaxPlayerCount = 8;
// The names of the race packs by player number; empty for the game's own races.
using RaceNames = std::array<std::wstring, kMaxPlayerCount + 1>;

// Saved games can't hold custom races, so a file next to the race packs remembers them by the name of the save.
void rememberRaces(const std::wstring& listPath, const std::wstring& savePath, const RaceNames& raceNames);
std::optional<RaceNames> recallRaces(const std::wstring& listPath, const std::wstring& savePath);

RaceNames readRaceNames(const std::wstring& listPath, const std::wstring& section);
