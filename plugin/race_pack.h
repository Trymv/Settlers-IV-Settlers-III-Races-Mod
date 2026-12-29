#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

constexpr size_t kColorsPerPalette = 4 * 256;
// Units have a second page for every shade, which the game fills with the player's colour.
constexpr size_t kColorsPerUnitPalette = 8 * 256;

struct PicturePosition {
    int32_t x;
    int32_t y;

    bool operator==(const PicturePosition&) const = default;
};

// A coordinate that leaves a picture where the game puts it.
constexpr int32_t kKeepPicture = INT32_MIN;

struct PositionMove {
    PicturePosition original;
    PicturePosition replacement;
};

struct BuildingPlacement {
    PositionMove flag{};
    std::vector<PositionMove> soldiers;
};

struct BuildingDoor {
    int32_t race;
    int32_t job;
    PicturePosition tile;
};

struct BuildingSmoke {
    int32_t race;
    int32_t job;
    PositionMove move;
};

struct WorkerStep {
    int32_t x;
    int32_t y;
    int32_t direction;
    // 0 hides the worker, 1 shows him, a negative number leaves it to the game.
    int32_t visibility;
};

struct WorkerRoute {
    int32_t race;
    int32_t job;
    std::vector<WorkerStep> steps;
};

// Where a building's pile of a good lies, relative to the building's map point.
struct PilePlace {
    int32_t race;
    int32_t job;
    int32_t good;
    // For carriers, and for new buildings only, because a pile can't move any more.
    PicturePosition tile;
    PicturePosition picture;
};

// A building that the original race doesn't have.
struct ExtraBuilding {
    int32_t building;
    // The building whose button, pictures and name it takes over.
    int32_t replacedBuilding;
    int32_t distributionPicture;
};

struct GoodsShare {
    int32_t building;
    int32_t good;
    int32_t percent;
};

// A soldier that fights from a distance, with the numbers of the game's effect pictures.
struct SoldierSpells {
    int32_t settlerType;
    int32_t maximumRange;
    int32_t projectilePicture;
    int32_t hitPicture;
    int32_t healPicture;
};

// One of the eight spells of the priests. It works like a spell of one of the game's races (sourceRace, sourceSlot).
struct PriestSpell {
    int32_t slot;
    int32_t sourceRace;
    int32_t sourceSlot;
    int32_t radius;
    // How many soldiers or things it reaches.
    int32_t limit;
    int32_t seconds;
    int32_t areaPicture;
    int32_t sound;
    // Shown on every soldier, or 0 for the usual picture.
    int32_t soldierPicture;
    // How many fields of ripe grain appear on free grass; growing grain nearby becomes ripe too. 0 for other spells.
    int32_t grainFieldCount;
};

struct BuildingCost {
    int32_t race;
    int32_t job;
    int32_t stone;
    int32_t boards;
    int32_t gold;
};

struct RaceTraits {
    // Builds and plants on desert like the Maya if it isn't 0.
    int32_t isDesertRace;
    // Where archers on towers look while no enemy is near.
    int32_t guardDirection;
};

// Entries for one of the files in the game's GameData folder.
struct GameDataEntries {
    std::string fileName;
    std::string raceId;
    std::string entries;
};

struct ReplacementImage {
    std::vector<uint8_t> data;
    const uint16_t* palette = nullptr;

    bool isHidden() const { return palette == nullptr; }
};

// Images of one custom race, keyed by the number of the original image each one replaces.
class RacePack {
public:
    bool load(const std::wstring& path);
    void convertPalettesToRgb555();
    const ReplacementImage* findReplacement(uint16_t originalImageNumber) const;
    const BuildingPlacement* findPlacement(uint16_t originalImageNumber) const;
    const BuildingDoor* findDoor(int race, int job) const;
    const BuildingSmoke* findSmoke(int race, int job) const;
    // Buildings with several jobs have routes of different lengths.
    const WorkerRoute* findRoute(int race, int job, size_t stepCount) const;
    const ReplacementImage* findInterfacePicture(int graphicsFile, int pictureIndex) const;
    const ReplacementImage* findUnitPicture(uint32_t originalImageNumber) const;
    // The recordings that can replace a sound; the game plays one of them.
    const std::vector<std::vector<uint8_t>>* findSounds(int soundNumber) const;
    // The path inside the folder of Settlers III, or an empty text.
    std::string findMusicTrack(const std::string& originalFileName) const;
    // The race of the game whose rules and buildings this race uses.
    int getBaseRace() const { return static_cast<int>(baseRace_); }
    const ReplacementImage* findMenuSymbol() const;
    const PilePlace* findPile(int race, int job, int good) const;
    const ReplacementImage* findGoodsPicture(uint16_t originalImageNumber) const;
    const std::vector<ExtraBuilding>& getExtraBuildings() const { return extraBuildings_; }
    const std::vector<GoodsShare>& getGoodsShares() const { return goodsShares_; }
    const std::vector<GameDataEntries>& getGameData() const { return gameData_; }
    // A text of the game in the words of this race, or null.
    const char* findText(uint32_t textNumber) const;
    const SoldierSpells* findSpells(int settlerType) const;
    const PriestSpell* findPriestSpell(int slot) const;
    const BuildingCost* findCost(int race, int job) const;
    const RaceTraits& getTraits() const { return traits_; }

private:
    std::vector<std::vector<uint16_t>> palettes_;
    std::unordered_map<uint16_t, ReplacementImage> images_;
    std::unordered_map<uint16_t, BuildingPlacement> placements_;
    std::vector<BuildingDoor> doors_;
    std::vector<BuildingSmoke> smokes_;
    std::vector<WorkerRoute> routes_;
    uint32_t interfaceFile_ = 0;
    std::unordered_map<uint16_t, ReplacementImage> interfacePictures_;
    std::vector<std::vector<uint16_t>> unitPalettes_;
    std::vector<ReplacementImage> unitPictures_;
    std::unordered_map<uint32_t, uint32_t> unitPictureIndexes_;
    std::unordered_map<uint32_t, std::vector<std::vector<uint8_t>>> sounds_;
    std::unordered_map<std::string, std::string> musicTracks_;
    uint32_t baseRace_ = 0;
    std::unordered_map<uint16_t, ReplacementImage> menuSymbols_;
    std::unordered_map<uint16_t, ReplacementImage> goodsPictures_;
    std::vector<PilePlace> piles_;
    std::vector<ExtraBuilding> extraBuildings_;
    std::vector<GoodsShare> goodsShares_;
    std::unordered_map<uint32_t, std::string> texts_;
    std::vector<GameDataEntries> gameData_;
    std::vector<SoldierSpells> spells_;
    std::vector<PriestSpell> priestSpells_;
    std::vector<BuildingCost> buildingCosts_;
    RaceTraits traits_{};
};
