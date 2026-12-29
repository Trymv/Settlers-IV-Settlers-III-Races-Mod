#include "custom_races.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "building_hook.h"
#include "building_rules_hook.h"
#include "click_hook.h"
#include "combat_hook.h"
#include "crash_guard.h"
#include "defence_hook.h"
#include "extra_building_hook.h"
#include "game_data_hook.h"
#include "goods_hook.h"
#include "local_slot_fix.h"
#include "race_choice.h"
#include "race_menu_hook.h"
#include "race_pack.h"
#include "saved_races.h"
#include "sound_hook.h"
#include "spell_hook.h"
#include "priest_spell_hook.h"
#include "statistics_hook.h"
#include "unit_hook.h"
#include "view_hook.h"

namespace {

constexpr size_t kMaxObjectCount = 0x10000;

struct LoadedRace {
    std::wstring name;
    std::unique_ptr<RacePack> pack;
};

// In the order in which the menu offers them.
std::vector<LoadedRace> loadedRaces;
std::array<const RacePack*, kMaxPlayerCount + 1> raceByPlayer{};
std::array<bool, kMaxPlayerCount + 1> hasLoggedReplacement{};
std::array<const uint8_t*, kMaxObjectCount> drawnPictureByObject{};
std::wstring logPath;
std::wstring settingsPath;
std::wstring savedRacesPath;
std::filesystem::path settlers3Directory;
bool hasCheckedPaletteFormat = false;

void writeLog(const std::string& message) {
    std::ofstream(logPath, std::ios::app) << message << '\n';
}

void loadRaces(const std::filesystem::path& racesDirectory) {
    std::vector<std::filesystem::path> packPaths;
    for (const auto& file : std::filesystem::directory_iterator(racesDirectory)) {
        if (file.path().extension() == L".s4race") {
            packPaths.push_back(file.path());
        }
    }
    std::sort(packPaths.begin(), packPaths.end());
    loadedRaces.clear();
    for (const auto& path : packPaths) {
        auto pack = std::make_unique<RacePack>();
        const bool isLoaded = pack->load(path.wstring());
        writeLog("Race pack " + path.filename().string() + (isLoaded ? ": loaded" : ": damaged or of another version"));
        if (isLoaded) {
            loadedRaces.push_back({path.stem().wstring(), std::move(pack)});
        }
    }
}

const RacePack* findRaceByName(const std::wstring& raceName) {
    const auto race = std::find_if(loadedRaces.begin(), loadedRaces.end(), [&raceName](const LoadedRace& candidate) {
        return _wcsicmp(candidate.name.c_str(), raceName.c_str()) == 0;
    });
    return race == loadedRaces.end() ? nullptr : race->pack.get();
}

std::wstring getRaceName(const RacePack* pack) {
    const auto race = std::find_if(loadedRaces.begin(), loadedRaces.end(),
                                   [pack](const LoadedRace& candidate) { return candidate.pack.get() == pack; });
    return race == loadedRaces.end() ? std::wstring() : race->name;
}

void assignRaces(const RaceNames& raceNames) {
    for (int playerNumber = 1; playerNumber <= kMaxPlayerCount; ++playerNumber) {
        const std::wstring& raceName = raceNames[playerNumber];
        raceByPlayer[playerNumber] = findRaceByName(raceName);
        if (!raceName.empty()) {
            writeLog("Player " + std::to_string(playerNumber) +
                     (raceByPlayer[playerNumber] != nullptr ? ": custom race" : ": race pack missing or damaged"));
        }
    }
}

// Saves from before the menu offered custom races use the races of the settings file.
void assignRacesOfSave(const std::wstring& savePath) {
    assignRaces(recallRaces(savedRacesPath, savePath).value_or(readRaceNames(settingsPath, L"Races")));
}

void rememberRacesOfSave(const std::wstring& savePath) {
    RaceNames raceNames;
    std::transform(raceByPlayer.begin(), raceByPlayer.end(), raceNames.begin(), getRaceName);
    rememberRaces(savedRacesPath, savePath, raceNames);
}

void assignChosenRace(int playerNumber, int customRace) {
    if (playerNumber == 1) {
        raceByPlayer.fill(nullptr);
    }
    if (playerNumber >= 1 && playerNumber <= kMaxPlayerCount && customRace != kNoCustomRace) {
        raceByPlayer[playerNumber] = loadedRaces[customRace].pack.get();
        writeLog("Player " + std::to_string(playerNumber) + ": custom race chosen in the menu");
    }
}

// The palette format depends on the display mode, which is only known once the game draws.
void matchPaletteFormat(const uint16_t* gamePalette) {
    if (!hasCheckedPaletteFormat && gamePalette != nullptr) {
        hasCheckedPaletteFormat = true;
        if (isRgb555Palette(gamePalette)) {
            for (const auto& race : loadedRaces) {
                race.pack->convertPalettesToRgb555();
            }
        }
    }
}

const RacePack* findRaceOfPlayer(int playerNumber) {
    return playerNumber < 0 || playerNumber > kMaxPlayerCount ? nullptr : raceByPlayer[playerNumber];
}

void applyCustomRace(int playerNumber, uint16_t objectNumber, GameObjectPicture& picture) {
    placePilesInPicture(&picture);
    const RacePack* race = findRaceOfPlayer(playerNumber);
    drawnPictureByObject[objectNumber] = nullptr;
    if (race == nullptr) {
        return;
    }
    matchPaletteFormat(picture.palette);
    const bool isReplaced = replaceBuildingImages(picture, *race);
    replaceSettlersInBuilding(picture, *race);
    if (isReplaced) {
        drawnPictureByObject[objectNumber] = picture.mainImage;
    }
    if (isReplaced && !hasLoggedReplacement[playerNumber]) {
        hasLoggedReplacement[playerNumber] = true;
        writeLog("Player " + std::to_string(playerNumber) + ": first building drawn with custom graphics");
    }
}

void applyCustomRaceToUnit(int playerNumber, GameObjectPicture& picture) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    const ReplacementImage* replacement = race == nullptr ? nullptr : findReplacementForUnit(picture.mainImage, *race);
    if (replacement != nullptr) {
        matchPaletteFormat(picture.palette);
        picture.mainImage = replacement->data.data();
        picture.palette = replacement->palette;
    }
}

const ExtraBuilding* findExtraBuilding(const RacePack& race, int building) {
    const auto& buildings = race.getExtraBuildings();
    const auto extraBuilding = std::find_if(buildings.begin(), buildings.end(), [building](const auto& candidate) {
        return candidate.building == building;
    });
    return extraBuilding == buildings.end() ? nullptr : &*extraBuilding;
}

// The original race doesn't have the building, so only custom races based on it can.
const ExtraBuilding* findExtraBuildingOfBaseRace(int baseRace, int building) {
    const ExtraBuilding* extraBuilding = nullptr;
    for (const auto& race : loadedRaces) {
        if (extraBuilding == nullptr && race.pack->getBaseRace() == baseRace) {
            extraBuilding = findExtraBuilding(*race.pack, building);
        }
    }
    return extraBuilding;
}

int findReplacedBuilding(int race, int building) {
    const ExtraBuilding* extraBuilding = findExtraBuildingOfBaseRace(race, building);
    return extraBuilding == nullptr ? building : extraBuilding->replacedBuilding;
}

int findDistributionPicture(int race, int building) {
    const ExtraBuilding* extraBuilding = findExtraBuildingOfBaseRace(race, building);
    return extraBuilding == nullptr ? 0 : extraBuilding->distributionPicture;
}

void sharePicturesOfExtraBuilding(const BuildingKind& building) {
    sharePictures(building.race, building.job);
}

int chooseBuilding(int playerNumber, int building) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    int chosenBuilding = building;
    if (race != nullptr) {
        for (const ExtraBuilding& extraBuilding : race->getExtraBuildings()) {
            if (extraBuilding.replacedBuilding == building) {
                chosenBuilding = extraBuilding.building;
                sharePictures(race->getBaseRace(), chosenBuilding);
            }
        }
    }
    return chosenBuilding;
}

const char* findText(int playerNumber, int textNumber) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race == nullptr ? nullptr : race->findText(static_cast<uint32_t>(textNumber));
}

const SoldierSpells* findSpells(int playerNumber, int settlerType) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race == nullptr ? nullptr : race->findSpells(settlerType);
}

const PriestSpell* findPriestSpell(int playerNumber, int slot) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race == nullptr ? nullptr : race->findPriestSpell(slot);
}

const BuildingCost* findCost(int playerNumber, int building) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race == nullptr ? nullptr : race->findCost(race->getBaseRace(), building);
}

bool isDesertRace(int playerNumber) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race != nullptr && race->getTraits().isDesertRace != 0;
}

bool hasDistantAttack(int playerNumber, int settlerType) {
    return findSpells(playerNumber, settlerType) != nullptr;
}

int findGuardDirection(int playerNumber) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    return race == nullptr ? kUsualGuardDirection : race->getTraits().guardDirection;
}

void replaceGoodsPicture(int playerNumber, GoodsPicture& picture) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    const ReplacementImage* replacement = race == nullptr ? nullptr : findReplacementForGoods(picture.image, *race);
    if (replacement != nullptr) {
        matchPaletteFormat(picture.palette);
        picture.image = replacement->data.data();
        picture.palette = replacement->palette;
    }
}

const PilePlace* findCustomPile(const BuildingKind& building, int good) {
    const RacePack* race = findRaceOfPlayer(building.playerNumber);
    return race == nullptr ? nullptr : race->findPile(building.race, building.job, good);
}

std::vector<GoodsShare> findShares(int playerNumber, int good) {
    std::vector<GoodsShare> shares;
    const RacePack* race = findRaceOfPlayer(playerNumber);
    if (race != nullptr) {
        std::copy_if(race->getGoodsShares().begin(), race->getGoodsShares().end(), std::back_inserter(shares),
                     [good](const GoodsShare& share) { return share.good == good; });
    }
    return shares;
}

void addGameData(const std::string& fileName, std::string& text) {
    for (const auto& race : loadedRaces) {
        for (const GameDataEntries& file : race.pack->getGameData()) {
            if (file.fileName == fileName) {
                writeLog(fileName + (addToRace(text, file.raceId, file.entries) ? ": extra entries added"
                                                                               : ": race not found"));
            }
        }
    }
}

const uint8_t* findDrawnPicture(uint16_t objectNumber) {
    return drawnPictureByObject[objectNumber];
}

const PicturePosition* findCustomDoor(const BuildingKind& building) {
    const RacePack* race = findRaceOfPlayer(building.playerNumber);
    const BuildingDoor* door = race == nullptr ? nullptr : race->findDoor(building.race, building.job);
    return door == nullptr ? nullptr : &door->tile;
}

void moveSmoke(const BuildingKind& building, PicturePosition& position) {
    const RacePack* race = findRaceOfPlayer(building.playerNumber);
    const BuildingSmoke* smoke = race == nullptr ? nullptr : race->findSmoke(building.race, building.job);
    if (smoke != nullptr) {
        applyMove(position, smoke->move);
    }
}

const WorkerStep* findCustomWorkerStep(const BuildingKind& building, uint32_t stepCount, uint32_t stepIndex) {
    const RacePack* race = findRaceOfPlayer(building.playerNumber);
    const WorkerRoute* route = race == nullptr ? nullptr : race->findRoute(building.race, building.job, stepCount);
    return route == nullptr || stepIndex >= stepCount ? nullptr : &route->steps[stepIndex];
}

void replacePicture(PictureAndPalette& picture, const ReplacementImage* replacement) {
    if (replacement != nullptr && !replacement->isHidden()) {
        matchPaletteFormat(picture.palette);
        picture = {replacement->data.data(), replacement->palette};
    }
}

void replacePlacementPreview(int playerNumber, PictureAndPalette& picture) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    if (race != nullptr) {
        replacePicture(picture, findReplacementForImage(picture.image, *race));
    }
}

void replaceInterfacePicture(int playerNumber, int graphicsFile, int pictureIndex, PictureAndPalette& picture) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    if (race != nullptr) {
        replacePicture(picture, race->findInterfacePicture(graphicsFile, pictureIndex));
    }
}

void replaceRaceSymbol(int customRace, PictureAndPalette& picture) {
    if (customRace < static_cast<int>(loadedRaces.size())) {
        replacePicture(picture, loadedRaces[customRace].pack->findMenuSymbol());
    }
}

int findCustomRaceOfPlayer(int playerNumber) {
    const RacePack* pack = findRaceOfPlayer(playerNumber);
    const auto race = std::find_if(loadedRaces.begin(), loadedRaces.end(),
                                   [pack](const LoadedRace& candidate) { return candidate.pack.get() == pack; });
    return race == loadedRaces.end() ? kNoCustomRace : static_cast<int>(race - loadedRaces.begin());
}

void replaceSound(int playerNumber, int soundNumber, SoundSample& sample) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    const auto* recordings = race == nullptr ? nullptr : race->findSounds(soundNumber);
    if (recordings != nullptr) {
        const auto& recording = (*recordings)[std::rand() % recordings->size()];
        sample = {recording.data(), static_cast<uint32_t>(recording.size())};
    }
}

std::string getLowerCaseFileName(const std::string& path) {
    std::string fileName = path.substr(path.find_last_of("/\\") + 1);
    std::transform(fileName.begin(), fileName.end(), fileName.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return fileName;
}

std::string replaceMusic(int playerNumber, const std::string& path) {
    const RacePack* race = findRaceOfPlayer(playerNumber);
    const std::string track = race == nullptr ? std::string() : race->findMusicTrack(getLowerCaseFileName(path));
    const std::filesystem::path newPath = settlers3Directory / track;
    std::error_code error;
    return track.empty() || !std::filesystem::exists(newPath, error) ? path : newPath.string();
}

// Both games usually lie next to each other, but the settings can name another folder.
std::filesystem::path findSettlers3Directory(const std::filesystem::path& racesDirectory) {
    wchar_t directory[MAX_PATH] = L"";
    GetPrivateProfileStringW(L"Paths", L"Settlers3", L"", directory, MAX_PATH,
                             (racesDirectory / L"CustomRaces.ini").c_str());
    return directory[0] != L'\0' ? std::filesystem::path(directory)
                                 : racesDirectory.parent_path().parent_path() / L"thesettlers3";
}

std::vector<int> getBaseRaces() {
    std::vector<int> baseRaces;
    for (const auto& race : loadedRaces) {
        baseRaces.push_back(race.pack->getBaseRace());
    }
    return baseRaces;
}

// The races work without it, so an unexpected game version only loses the guard.
void startCrashGuard(uint8_t* gameImageBase) {
    const bool isActive = isCrashGuardSupported(gameImageBase) && installCrashGuard(gameImageBase);
    writeLog(isActive ? "Crash guard active" : "Crash guard inactive");
}

void startLocalSlotFix(uint8_t* gameImageBase) {
    const bool isActive = isLocalSlotCodeSupported(gameImageBase) && installLocalSlotFix(gameImageBase);
    writeLog(isActive ? "Start menu repair active" : "Start menu repair inactive");
}

}  // namespace

bool startCustomRaces(uint8_t* gameImageBase, const std::wstring& racesDirectory) {
    logPath = racesDirectory + L"\\CustomRaces.log";
    std::ofstream(logPath, std::ios::trunc) << "Custom races plugin started\n";
    settlers3Directory = findSettlers3Directory(racesDirectory);
    settingsPath = racesDirectory + L"\\CustomRaces.ini";
    savedRacesPath = racesDirectory + L"\\SavedRaces.ini";
    startCrashGuard(gameImageBase);
    startLocalSlotFix(gameImageBase);
    loadRaces(racesDirectory);
    assignRaces(readRaceNames(settingsPath, L"Races"));
    const bool isHooked =
        isBuildingCodeSupported(gameImageBase) && isViewCodeSupported(gameImageBase) &&
        isClickCodeSupported(gameImageBase) && isUnitCodeSupported(gameImageBase) &&
        isSoundCodeSupported(gameImageBase) && isRaceMenuCodeSupported(gameImageBase) &&
        isStatisticsCodeSupported(gameImageBase) && isGameDataCodeSupported(gameImageBase) &&
        isExtraBuildingCodeSupported(gameImageBase) && isGoodsCodeSupported(gameImageBase) &&
        isSpellCodeSupported(gameImageBase) && isPriestSpellCodeSupported(gameImageBase) &&
        isBuildingRulesCodeSupported(gameImageBase) && isCombatCodeSupported(gameImageBase) &&
        isDefenceCodeSupported(gameImageBase) &&
        installBuildingHooks(gameImageBase, {sharePicturesOfExtraBuilding, applyCustomRace, findCustomDoor, moveSmoke, findCustomWorkerStep}) &&
        installViewHooks(gameImageBase, {replacePlacementPreview, replaceInterfacePicture, replaceRaceSymbol}) &&
        installClickHook(gameImageBase, findDrawnPicture) && installUnitHooks(gameImageBase, applyCustomRaceToUnit) &&
        installSoundHooks(gameImageBase, {replaceSound, replaceMusic}) &&
        installRaceMenuHooks(gameImageBase, getBaseRaces(), {assignChosenRace, assignRacesOfSave, rememberRacesOfSave}) &&
        installStatisticsHooks(gameImageBase, findCustomRaceOfPlayer) &&
        installGameDataHook(gameImageBase, addGameData) &&
        installExtraBuildingHooks(gameImageBase,
                                  {chooseBuilding, findReplacedBuilding, findDistributionPicture, findText}) &&
        installGoodsHooks(gameImageBase, {replaceGoodsPicture, findCustomPile, findShares}) &&
        installSpellHooks(gameImageBase, findSpells) &&
        installPriestSpellHooks(gameImageBase, findPriestSpell) &&
        installBuildingRulesHooks(gameImageBase, {findCost, isDesertRace}) &&
        installCombatHooks(gameImageBase, {hasDistantAttack, findGuardDirection}) &&
        installDefenceHook(gameImageBase);
    writeLog(isHooked ? "Game version supported, plugin active" : "Unsupported game version, plugin inactive");
    return isHooked;
}
