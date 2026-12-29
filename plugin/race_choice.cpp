#include "race_choice.h"

namespace {

int getRaceBeforeStep(int targetRace, bool isForward) {
    const int previousRace = isForward ? targetRace - 1 : targetRace + 1;
    return (previousRace + kOriginalChoiceCount) % kOriginalChoiceCount;
}

}  // namespace

RaceChoice prepareRaceStep(const RaceChoice& current, bool isForward, const std::vector<int>& baseRaces) {
    const int customRaceCount = static_cast<int>(baseRaces.size());
    const bool isCustom = current.customRace != kNoCustomRace;
    const int lastRaceBeforeCustom = isForward ? kRandomRace : 0;
    if (!isCustom && (current.race != lastRaceBeforeCustom || customRaceCount == 0)) {
        return current;
    }
    const int firstCustomRace = isForward ? 0 : customRaceCount - 1;
    const int nextCustomRace = isCustom ? current.customRace + (isForward ? 1 : -1) : firstCustomRace;
    if (nextCustomRace < 0 || nextCustomRace >= customRaceCount) {
        return {getRaceBeforeStep(isForward ? 0 : kRandomRace, isForward)};
    }
    return {getRaceBeforeStep(baseRaces[nextCustomRace], isForward), nextCustomRace};
}

int pickCustomRace(int number, int originalRaceCount) {
    return number < originalRaceCount ? kNoCustomRace : number - originalRaceCount;
}
