#include "priest_spell_hook.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kSpellFunctionsAddress = 0xC00838;
constexpr uintptr_t kFirstSpellAddress = 0xF35D0;
constexpr int kSpellRaceCount = 5;
constexpr int kSpellsPerRace = 8;
constexpr int kSpellCount = kSpellRaceCount * kSpellsPerRace;
constexpr int kTicksPerSecond = 14;

// Both instructions read which table of the caster's race holds the pictures and sounds that follow a spell.
constexpr uintptr_t kReadPicturesAddress = 0xF5D2E;
constexpr uintptr_t kReadSoundsAddress = 0xF5D3C;
constexpr uintptr_t kPictureTablesAddress = 0xC0091C;
constexpr uintptr_t kSoundTablesAddress = 0xC008D8;
constexpr uint8_t kReadTableCode[] = {0x8B, 0x04, 0xBD};
constexpr size_t kReadTableSize = 7;

// Three spells show a fixed picture on every soldier they reach.
struct SoldierPicture {
    int race;
    int slot;
    uintptr_t instruction;
    uint8_t picture;
};
constexpr SoldierPicture kSoldierPictures[] = {{0, 4, 0xF3D03, 0x36}, {0, 5, 0xF3E20, 0x36}, {1, 4, 0xF42E3, 0x2D}};
// What the game knows about a field of grain. It grows a stage when it has counted enough steps.
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr int kObjectCount = 0x10000;
constexpr uintptr_t kPlantVtableAddress = 0xC59F44;
constexpr size_t kPlantTypeOffset = 0x0C;
constexpr size_t kObjectFlagsOffset = 0x14;
constexpr size_t kObjectPositionOffset = 0x18;
constexpr size_t kGrowthStageOffset = 0x45;
constexpr size_t kGrowthStepOffset = 0x48;
constexpr uint16_t kFirstGrainType = 209;
constexpr uint16_t kLastGrainType = 210;
// The growing spell of the Mayas marks all plants that it reaches.
constexpr uint32_t kGrowsFasterFlag = 0x100000;
constexpr uint8_t kLastGrowingStage = 2;
constexpr int32_t kLastStepOfStage = 29;
// The game's own steps when a farmer sows and when a spell lets things appear.
constexpr uintptr_t kMapSizeAddress = 0x1054138;
constexpr uintptr_t kPlantMapAddress = 0x11630E0;
constexpr uintptr_t kIsFreeForGrainAddress = 0x14E490;
constexpr uintptr_t kCreateObjectAddress = 0x163940;
constexpr uintptr_t kMarkGroundAddress = 0x163510;
constexpr uint8_t kIsFreeForGrainCode[] = {0x55, 0x8B, 0xEC, 0xA1};
constexpr uint8_t kCreateObjectCode[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
constexpr uint8_t kMarkGroundCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
// The steps from a tile to all tiles around it, from the inside to the outside, and the last step of every radius.
constexpr uintptr_t kTileStepsAddress = 0xD69968;
constexpr uintptr_t kLastStepOfRadiusAddress = 0xD7CF3A;
constexpr size_t kLastStepEntrySize = 4;
constexpr uint8_t kPushByte = 0x6A;

struct SpellCast {
    int32_t playerNumber;
    int32_t race;
    int32_t x;
    int32_t y;
    int32_t radius;
    int32_t limit;
    int32_t duration;
    uint32_t flags;
    int32_t caster;
};

// The game's table of numbers for the eight spells of a race.
struct SpellTable {
    std::array<int32_t, 2> header;
    std::array<int32_t, kSpellsPerRace> values;
};

struct TileStep {
    int8_t x;
    int8_t y;
    int8_t ring;
    int8_t direction;
};

using IsFreeForGrainFunction = int(__cdecl*)(int x, int y);
using CreateObjectFunction = int(__stdcall*)(int x, int y, int type, int variant, int isRipe, int number, void* save);
using MarkGroundFunction = void(__stdcall*)(int x, int y, int type, int isRedrawn);
using SpellFunction = int(__fastcall*)(SpellCast* cast);

uint8_t* imageBase = nullptr;
FindPriestSpellCallback findPriestSpell = nullptr;
std::array<SpellFunction, kSpellCount> originalSpells{};
SpellTable customPictures{};
SpellTable customSounds{};
void* readPicturesReturnAddress = nullptr;
void* readSoundsReturnAddress = nullptr;

int getSpellIndex(int race, int slot) {
    return race * kSpellsPerRace + slot;
}

// Shows another picture on the soldiers as long as it exists.
class SoldierPictureChange {
public:
    explicit SoldierPictureChange(const PriestSpell& spell) {
        const auto found = std::find_if(std::begin(kSoldierPictures), std::end(kSoldierPictures), [&](const auto& known) {
            return known.race == spell.sourceRace && known.slot == spell.sourceSlot;
        });
        if (found != std::end(kSoldierPictures) && spell.soldierPicture != 0) {
            original_ = found;
            write(static_cast<uint8_t>(spell.soldierPicture));
        }
    }
    ~SoldierPictureChange() {
        if (original_ != nullptr) {
            write(original_->picture);
        }
    }
    SoldierPictureChange(const SoldierPictureChange&) = delete;
    SoldierPictureChange& operator=(const SoldierPictureChange&) = delete;

private:
    void write(uint8_t picture) const { writeProtected(imageBase + original_->instruction + 1, &picture, 1); }

    const SoldierPicture* original_ = nullptr;
};

bool isMarkedGrowingGrain(const uint8_t* object) {
    const auto type = readField<uint16_t>(object, kPlantTypeOffset);
    return readField<const uint8_t*>(object, 0) == imageBase + kPlantVtableAddress && type >= kFirstGrainType &&
           type <= kLastGrainType && (readField<uint32_t>(object, kObjectFlagsOffset) & kGrowsFasterFlag) != 0 &&
           object[kGrowthStageOffset] <= kLastGrowingStage;
}

bool isWithinRadius(const uint8_t* object, const SpellCast& cast) {
    const auto position = readField<uint32_t>(object, kObjectPositionOffset);
    const int distanceX = static_cast<int>(position & 0xFFFF) - cast.x;
    const int distanceY = static_cast<int>(position >> 16) - cast.y;
    return std::max(std::abs(distanceX), std::abs(distanceY)) <= cast.radius;
}

// The game itself finishes the last step, so that the farmers find the ripe grain.
void ripenGrain(const SpellCast& cast) {
    for (int i = 0; i < kObjectCount; ++i) {
        auto* object = readField<uint8_t*>(imageBase, kObjectTableAddress + i * sizeof(void*));
        if (object != nullptr && isMarkedGrowingGrain(object) && isWithinRadius(object, cast)) {
            object[kGrowthStageOffset] = kLastGrowingStage;
            writeField(object, kGrowthStepOffset, kLastStepOfStage);
        }
    }
}

bool isFreeForGrain(int x, int y) {
    const auto mapSize = readField<int32_t>(imageBase, kMapSizeAddress);
    // The game also looks at the tiles around this one.
    if (x < 1 || y < 1 || x >= mapSize - 1 || y >= mapSize - 1) {
        return false;
    }
    const auto* plantMap = readField<const uint16_t*>(imageBase, kPlantMapAddress);
    return plantMap[y * mapSize + x] == 0 &&
           reinterpret_cast<IsFreeForGrainFunction>(imageBase + kIsFreeForGrainAddress)(x, y) != 0;
}

void placeRipeGrain(int x, int y) {
    reinterpret_cast<CreateObjectFunction>(imageBase + kCreateObjectAddress)(x, y, kFirstGrainType, 0, 1, 0, nullptr);
    reinterpret_cast<MarkGroundFunction>(imageBase + kMarkGroundAddress)(x, y, kFirstGrainType, 0);
}

int growGrainOnGrass(const SpellCast& cast, int fieldCount) {
    const auto* steps = reinterpret_cast<const TileStep*>(imageBase + kTileStepsAddress);
    const int lastStep = readField<uint16_t>(imageBase, kLastStepOfRadiusAddress + cast.radius * kLastStepEntrySize);
    int grownCount = 0;
    for (int i = 0; i <= lastStep && grownCount < fieldCount; ++i) {
        const int x = cast.x + steps[i].x;
        const int y = cast.y + steps[i].y;
        if (isFreeForGrain(x, y)) {
            placeRipeGrain(x, y);
            ++grownCount;
        }
    }
    return grownCount;
}

int castSpell(int spellIndex, SpellCast* cast) {
    const PriestSpell* spell = findPriestSpell(cast->playerNumber, spellIndex % kSpellsPerRace);
    if (spell == nullptr) {
        return originalSpells[spellIndex](cast);
    }
    SpellCast changedCast = *cast;
    changedCast.radius = spell->radius;
    changedCast.limit = spell->limit;
    changedCast.duration = spell->seconds * kTicksPerSecond;
    const SoldierPictureChange pictureChange(*spell);
    int reachedCount = originalSpells[getSpellIndex(spell->sourceRace, spell->sourceSlot)](&changedCast);
    if (spell->grainFieldCount > 0) {
        ripenGrain(changedCast);
        reachedCount += growGrainOnGrass(changedCast, spell->grainFieldCount);
    }
    return reachedCount;
}

template <int spellIndex>
int __fastcall castSpellWithCustomRace(SpellCast* cast) {
    return castSpell(spellIndex, cast);
}

template <int... spellIndexes>
std::array<SpellFunction, kSpellCount> createSpellFunctions(std::integer_sequence<int, spellIndexes...>) {
    return {&castSpellWithCustomRace<spellIndexes>...};
}

const SpellTable* chooseTable(uintptr_t tablesAddress, int32_t PriestSpell::*value, SpellTable& customTable,
                              const SpellCast* cast) {
    const auto original = readField<const SpellTable*>(imageBase, tablesAddress + cast->race * sizeof(void*));
    customTable = *original;
    for (int slot = 0; slot < kSpellsPerRace; ++slot) {
        const PriestSpell* spell = findPriestSpell(cast->playerNumber, slot);
        if (spell != nullptr) {
            customTable.values[slot] = spell->*value;
        }
    }
    return &customTable;
}

const SpellTable* __cdecl choosePictures(const SpellCast* cast) {
    return chooseTable(kPictureTablesAddress, &PriestSpell::areaPicture, customPictures, cast);
}

const SpellTable* __cdecl chooseSounds(const SpellCast* cast) {
    return chooseTable(kSoundTablesAddress, &PriestSpell::sound, customSounds, cast);
}

// Both replace "mov eax, [tables + race]"; the code after them sets edx again, but still needs ecx.
__declspec(naked) void readPicturesWithCustomRace() {
    __asm {
        push ecx
        lea eax, [ebp - 38h]
        push eax
        call choosePictures
        add esp, 4
        pop ecx
        jmp readPicturesReturnAddress
    }
}

__declspec(naked) void readSoundsWithCustomRace() {
    __asm {
        push ecx
        lea eax, [ebp - 38h]
        push eax
        call chooseSounds
        add esp, 4
        pop ecx
        jmp readSoundsReturnAddress
    }
}

bool isReadingTable(const uint8_t* instruction, const uint8_t* tables) {
    return hasBytes(instruction, kReadTableCode, sizeof(kReadTableCode)) &&
           readField<const uint8_t*>(instruction, sizeof(kReadTableCode)) == tables;
}

}  // namespace

bool isPriestSpellCodeSupported(const uint8_t* gameImageBase) {
    const bool areSoldierPicturesKnown =
        std::all_of(std::begin(kSoldierPictures), std::end(kSoldierPictures), [=](const SoldierPicture& known) {
            const uint8_t expected[] = {kPushByte, known.picture};
            return hasBytes(gameImageBase + known.instruction, expected, sizeof(expected));
        });
    return areSoldierPicturesKnown &&
           hasBytes(gameImageBase + kIsFreeForGrainAddress, kIsFreeForGrainCode, sizeof(kIsFreeForGrainCode)) &&
           hasBytes(gameImageBase + kCreateObjectAddress, kCreateObjectCode, sizeof(kCreateObjectCode)) &&
           hasBytes(gameImageBase + kMarkGroundAddress, kMarkGroundCode, sizeof(kMarkGroundCode)) &&
           isReadable(gameImageBase + kSpellFunctionsAddress, kSpellCount * sizeof(SpellFunction)) &&
           readField<const uint8_t*>(gameImageBase, kSpellFunctionsAddress) == gameImageBase + kFirstSpellAddress &&
           isReadingTable(gameImageBase + kReadPicturesAddress, gameImageBase + kPictureTablesAddress) &&
           isReadingTable(gameImageBase + kReadSoundsAddress, gameImageBase + kSoundTablesAddress);
}

bool installPriestSpellHooks(uint8_t* gameImageBase, FindPriestSpellCallback findPriestSpellCallback) {
    imageBase = gameImageBase;
    findPriestSpell = findPriestSpellCallback;
    originalSpells = readField<std::array<SpellFunction, kSpellCount>>(gameImageBase, kSpellFunctionsAddress);
    readPicturesReturnAddress = gameImageBase + kReadPicturesAddress + kReadTableSize;
    readSoundsReturnAddress = gameImageBase + kReadSoundsAddress + kReadTableSize;
    const auto spells = createSpellFunctions(std::make_integer_sequence<int, kSpellCount>());
    return writeProtected(gameImageBase + kSpellFunctionsAddress, spells.data(), sizeof(spells)) &&
           replaceWithJump(gameImageBase + kReadPicturesAddress, kReadTableSize, &readPicturesWithCustomRace) &&
           replaceWithJump(gameImageBase + kReadSoundsAddress, kReadTableSize, &readSoundsWithCustomRace);
}
