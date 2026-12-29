#include "race_pack.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {

constexpr char kPackMagic[] = "S4RACE11";
constexpr size_t kPackMagicLength = 8;
constexpr uint32_t kMaxPaletteCount = 4096;
constexpr uint32_t kMaxImageCount = 65536;
constexpr uint32_t kMaxSoldierCount = 64;
constexpr uint32_t kMaxEntryCount = 1024;

class PackReader {
public:
    explicit PackReader(std::vector<uint8_t> content) : content_(std::move(content)) {}

    bool read(void* target, size_t size) {
        if (size > content_.size() - position_) {
            return false;
        }
        if (size > 0) {
            std::memcpy(target, content_.data() + position_, size);
        }
        position_ += size;
        return true;
    }

    size_t getRemainingSize() const { return content_.size() - position_; }

private:
    std::vector<uint8_t> content_;
    size_t position_ = 0;
};

std::vector<uint8_t> readWholeFile(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool readMagic(PackReader& reader) {
    char magic[kPackMagicLength];
    return reader.read(magic, sizeof(magic)) && std::memcmp(magic, kPackMagic, sizeof(magic)) == 0;
}

bool readPalettes(PackReader& reader, size_t colorCount, std::vector<std::vector<uint16_t>>& palettes) {
    uint32_t paletteCount = 0;
    if (!reader.read(&paletteCount, sizeof(paletteCount)) || paletteCount > kMaxPaletteCount) {
        return false;
    }
    palettes.assign(paletteCount, std::vector<uint16_t>(colorCount));
    for (auto& palette : palettes) {
        if (!reader.read(palette.data(), palette.size() * sizeof(uint16_t))) {
            return false;
        }
    }
    return true;
}

struct ImageRecordHeader {
    uint32_t originalImageNumber;
    int32_t paletteIndex;
    uint32_t dataSize;
};

bool readImage(PackReader& reader, const std::vector<std::vector<uint16_t>>& palettes,
               std::unordered_map<uint16_t, ReplacementImage>& images) {
    ImageRecordHeader header{};
    if (!reader.read(&header, sizeof(header)) || header.dataSize > reader.getRemainingSize() ||
        header.paletteIndex >= static_cast<int32_t>(palettes.size())) {
        return false;
    }
    ReplacementImage image;
    image.data.resize(header.dataSize);
    if (header.paletteIndex >= 0) {
        image.palette = palettes[header.paletteIndex].data();
    }
    const bool isRead = reader.read(image.data.data(), header.dataSize);
    images[static_cast<uint16_t>(header.originalImageNumber)] = std::move(image);
    return isRead;
}

bool readPlacement(PackReader& reader, std::unordered_map<uint16_t, BuildingPlacement>& placements) {
    uint32_t originalImageNumber = 0;
    uint32_t soldierCount = 0;
    BuildingPlacement placement;
    if (!reader.read(&originalImageNumber, sizeof(originalImageNumber)) ||
        !reader.read(&placement.flag, sizeof(placement.flag)) ||
        !reader.read(&soldierCount, sizeof(soldierCount)) || soldierCount > kMaxSoldierCount) {
        return false;
    }
    placement.soldiers.resize(soldierCount);
    const bool isRead = reader.read(placement.soldiers.data(), soldierCount * sizeof(PositionMove));
    placements[static_cast<uint16_t>(originalImageNumber)] = std::move(placement);
    return isRead;
}

bool readImages(PackReader& reader, const std::vector<std::vector<uint16_t>>& palettes,
                std::unordered_map<uint16_t, ReplacementImage>& images) {
    uint32_t imageCount = 0;
    bool isValid = reader.read(&imageCount, sizeof(imageCount)) && imageCount <= kMaxImageCount;
    for (uint32_t i = 0; isValid && i < imageCount; ++i) {
        isValid = readImage(reader, palettes, images);
    }
    return isValid;
}

bool readUnitPictures(PackReader& reader, const std::vector<std::vector<uint16_t>>& palettes,
                      std::vector<ReplacementImage>& pictures) {
    uint32_t pictureCount = 0;
    bool isValid = reader.read(&pictureCount, sizeof(pictureCount)) && pictureCount <= kMaxImageCount;
    for (uint32_t i = 0; isValid && i < pictureCount; ++i) {
        uint32_t paletteIndex = 0;
        uint32_t dataSize = 0;
        isValid = reader.read(&paletteIndex, sizeof(paletteIndex)) && reader.read(&dataSize, sizeof(dataSize)) &&
                  paletteIndex < palettes.size() && dataSize <= reader.getRemainingSize();
        if (isValid) {
            ReplacementImage& picture = pictures.emplace_back();
            picture.data.resize(dataSize);
            picture.palette = palettes[paletteIndex].data();
            isValid = reader.read(picture.data.data(), dataSize);
        }
    }
    return isValid;
}

bool readUnitPictureIndexes(PackReader& reader, size_t pictureCount, std::unordered_map<uint32_t, uint32_t>& indexes) {
    uint32_t originalCount = 0;
    bool isValid = reader.read(&originalCount, sizeof(originalCount)) && originalCount <= kMaxImageCount;
    for (uint32_t i = 0; isValid && i < originalCount; ++i) {
        uint32_t originalNumber = 0;
        uint32_t pictureIndex = 0;
        isValid = reader.read(&originalNumber, sizeof(originalNumber)) &&
                  reader.read(&pictureIndex, sizeof(pictureIndex)) && pictureIndex < pictureCount;
        indexes[originalNumber] = pictureIndex;
    }
    return isValid;
}

// Reads a size and that many bytes.
template <typename Content>
bool readSized(PackReader& reader, Content& content) {
    uint32_t size = 0;
    if (!reader.read(&size, sizeof(size)) || size > reader.getRemainingSize()) {
        return false;
    }
    content.resize(size);
    return reader.read(content.data(), size);
}

bool readSounds(PackReader& reader, std::unordered_map<uint32_t, std::vector<std::vector<uint8_t>>>& sounds) {
    uint32_t soundCount = 0;
    bool isValid = reader.read(&soundCount, sizeof(soundCount)) && soundCount <= kMaxEntryCount;
    for (uint32_t i = 0; isValid && i < soundCount; ++i) {
        uint32_t soundNumber = 0;
        uint32_t alternativeCount = 0;
        isValid = reader.read(&soundNumber, sizeof(soundNumber)) &&
                  reader.read(&alternativeCount, sizeof(alternativeCount)) && alternativeCount <= kMaxEntryCount;
        for (uint32_t j = 0; isValid && j < alternativeCount; ++j) {
            isValid = readSized(reader, sounds[soundNumber].emplace_back());
        }
    }
    return isValid;
}

bool readMusicTracks(PackReader& reader, std::unordered_map<std::string, std::string>& musicTracks) {
    uint32_t trackCount = 0;
    bool isValid = reader.read(&trackCount, sizeof(trackCount)) && trackCount <= kMaxEntryCount;
    for (uint32_t i = 0; isValid && i < trackCount; ++i) {
        std::string originalFileName;
        isValid = readSized(reader, originalFileName) && readSized(reader, musicTracks[originalFileName]);
    }
    return isValid;
}

bool readTexts(PackReader& reader, std::unordered_map<uint32_t, std::string>& texts) {
    uint32_t textCount = 0;
    bool isValid = reader.read(&textCount, sizeof(textCount)) && textCount <= kMaxEntryCount;
    for (uint32_t i = 0; isValid && i < textCount; ++i) {
        uint32_t textNumber = 0;
        isValid = reader.read(&textNumber, sizeof(textNumber)) && readSized(reader, texts[textNumber]);
    }
    return isValid;
}

bool readGameData(PackReader& reader, std::vector<GameDataEntries>& gameData) {
    uint32_t fileCount = 0;
    bool isValid = reader.read(&fileCount, sizeof(fileCount)) && fileCount <= kMaxEntryCount;
    for (uint32_t i = 0; isValid && i < fileCount; ++i) {
        GameDataEntries& file = gameData.emplace_back();
        isValid = readSized(reader, file.fileName) && readSized(reader, file.raceId) && readSized(reader, file.entries);
    }
    return isValid;
}

template <typename Entry>
bool readEntries(PackReader& reader, std::vector<Entry>& entries) {
    uint32_t entryCount = 0;
    if (!reader.read(&entryCount, sizeof(entryCount)) || entryCount > kMaxEntryCount) {
        return false;
    }
    entries.resize(entryCount);
    return reader.read(entries.data(), entryCount * sizeof(Entry));
}

bool readRoutes(PackReader& reader, std::vector<WorkerRoute>& routes) {
    uint32_t routeCount = 0;
    bool isValid = reader.read(&routeCount, sizeof(routeCount)) && routeCount <= kMaxEntryCount;
    for (uint32_t i = 0; isValid && i < routeCount; ++i) {
        WorkerRoute& route = routes.emplace_back();
        isValid = reader.read(&route.race, sizeof(route.race)) && reader.read(&route.job, sizeof(route.job)) &&
                  readEntries(reader, route.steps);
    }
    return isValid;
}

void convertToRgb555(std::vector<uint16_t>& palette) {
    for (auto& color : palette) {
        color = static_cast<uint16_t>(((color >> 1) & 0x7FE0) | (color & 0x1F));
    }
}

template <typename Entry>
const Entry* findByBuilding(const std::vector<Entry>& entries, int race, int job) {
    const auto entry = std::find_if(entries.begin(), entries.end(), [race, job](const Entry& candidate) {
        return candidate.race == race && candidate.job == job;
    });
    return entry == entries.end() ? nullptr : &*entry;
}

const ReplacementImage* findImage(const std::unordered_map<uint16_t, ReplacementImage>& images, uint16_t number) {
    const auto image = images.find(number);
    return image == images.end() ? nullptr : &image->second;
}

}  // namespace

bool RacePack::load(const std::wstring& path) {
    PackReader reader(readWholeFile(path));
    bool isValid = readMagic(reader) && readPalettes(reader, kColorsPerPalette, palettes_) && readImages(reader, palettes_, images_);
    uint32_t placementCount = 0;
    isValid = isValid && reader.read(&placementCount, sizeof(placementCount)) && placementCount <= kMaxImageCount;
    for (uint32_t i = 0; isValid && i < placementCount; ++i) {
        isValid = readPlacement(reader, placements_);
    }
    return isValid && readEntries(reader, doors_) && readEntries(reader, smokes_) && readRoutes(reader, routes_) &&
           reader.read(&interfaceFile_, sizeof(interfaceFile_)) && readImages(reader, palettes_, interfacePictures_) &&
           readPalettes(reader, kColorsPerUnitPalette, unitPalettes_) &&
           readUnitPictures(reader, unitPalettes_, unitPictures_) &&
           readUnitPictureIndexes(reader, unitPictures_.size(), unitPictureIndexes_) &&
           readSounds(reader, sounds_) && readMusicTracks(reader, musicTracks_) &&
           reader.read(&baseRace_, sizeof(baseRace_)) && readImages(reader, palettes_, menuSymbols_) &&
           readImages(reader, palettes_, goodsPictures_) && readEntries(reader, piles_) &&
           readEntries(reader, extraBuildings_) && readEntries(reader, goodsShares_) && readTexts(reader, texts_) &&
           readGameData(reader, gameData_) && readEntries(reader, spells_) &&
           readEntries(reader, priestSpells_) && readEntries(reader, buildingCosts_) &&
           reader.read(&traits_, sizeof(traits_));
}

void RacePack::convertPalettesToRgb555() {
    for (auto* palettes : {&palettes_, &unitPalettes_}) {
        for (auto& palette : *palettes) {
            convertToRgb555(palette);
        }
    }
}

const ReplacementImage* RacePack::findReplacement(uint16_t originalImageNumber) const {
    return findImage(images_, originalImageNumber);
}

const BuildingPlacement* RacePack::findPlacement(uint16_t originalImageNumber) const {
    const auto placement = placements_.find(originalImageNumber);
    return placement == placements_.end() ? nullptr : &placement->second;
}

const BuildingDoor* RacePack::findDoor(int race, int job) const {
    return findByBuilding(doors_, race, job);
}

const BuildingSmoke* RacePack::findSmoke(int race, int job) const {
    return findByBuilding(smokes_, race, job);
}

const WorkerRoute* RacePack::findRoute(int race, int job, size_t stepCount) const {
    const auto route = std::find_if(routes_.begin(), routes_.end(), [=](const WorkerRoute& candidate) {
        return candidate.race == race && candidate.job == job && candidate.steps.size() == stepCount;
    });
    return route == routes_.end() ? nullptr : &*route;
}

const ReplacementImage* RacePack::findInterfacePicture(int graphicsFile, int pictureIndex) const {
    if (graphicsFile != static_cast<int>(interfaceFile_)) {
        return nullptr;
    }
    return findImage(interfacePictures_, static_cast<uint16_t>(pictureIndex));
}

const ReplacementImage* RacePack::findUnitPicture(uint32_t originalImageNumber) const {
    const auto index = unitPictureIndexes_.find(originalImageNumber);
    return index == unitPictureIndexes_.end() ? nullptr : &unitPictures_[index->second];
}

const std::vector<std::vector<uint8_t>>* RacePack::findSounds(int soundNumber) const {
    const auto sounds = sounds_.find(static_cast<uint32_t>(soundNumber));
    return sounds == sounds_.end() || sounds->second.empty() ? nullptr : &sounds->second;
}

const ReplacementImage* RacePack::findMenuSymbol() const {
    return findImage(menuSymbols_, 0);
}

const PilePlace* RacePack::findPile(int race, int job, int good) const {
    const auto pile = std::find_if(piles_.begin(), piles_.end(), [=](const PilePlace& candidate) {
        return candidate.race == race && candidate.job == job && candidate.good == good;
    });
    return pile == piles_.end() ? nullptr : &*pile;
}

const ReplacementImage* RacePack::findGoodsPicture(uint16_t originalImageNumber) const {
    return findImage(goodsPictures_, originalImageNumber);
}

const char* RacePack::findText(uint32_t textNumber) const {
    const auto text = texts_.find(textNumber);
    return text == texts_.end() ? nullptr : text->second.c_str();
}

const SoldierSpells* RacePack::findSpells(int settlerType) const {
    const auto spells = std::find_if(spells_.begin(), spells_.end(), [settlerType](const SoldierSpells& candidate) {
        return candidate.settlerType == settlerType;
    });
    return spells == spells_.end() ? nullptr : &*spells;
}

const PriestSpell* RacePack::findPriestSpell(int slot) const {
    const auto spell = std::find_if(priestSpells_.begin(), priestSpells_.end(),
                                    [slot](const PriestSpell& candidate) { return candidate.slot == slot; });
    return spell == priestSpells_.end() ? nullptr : &*spell;
}

const BuildingCost* RacePack::findCost(int race, int job) const {
    return findByBuilding(buildingCosts_, race, job);
}

std::string RacePack::findMusicTrack(const std::string& originalFileName) const {
    const auto track = musicTracks_.find(originalFileName);
    return track == musicTracks_.end() ? std::string() : track->second;
}
