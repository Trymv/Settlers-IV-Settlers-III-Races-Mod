#pragma once
#include <vector>

// The menu goes through the game's own races, then "random", and then the custom races.
constexpr int kOriginalChoiceCount = 6;
constexpr int kRandomRace = kOriginalChoiceCount - 1;
constexpr int kNoCustomRace = -1;

struct RaceChoice {
    int race;
    int customRace = kNoCustomRace;

    bool operator==(const RaceChoice&) const = default;
};

// What follows the current choice if a custom race is involved. The race is the one from which the game's
// own step leads to the right race; without a custom race involved, the choice stays the same.
RaceChoice prepareRaceStep(const RaceChoice& current, bool isForward, const std::vector<int>& baseRaces);

// Gives every race the same chance: the custom race for a number below the count of all races, or none if the game
// should draw one of its own.
int pickCustomRace(int number, int originalRaceCount);
