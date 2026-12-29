#include "spell_hook.h"

#include <array>

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kMedicRulesAddress = 0xDCE1F4;
constexpr uintptr_t kIsMedicTargetValidAddress = 0x198570;
constexpr uintptr_t kFindMedicTargetNearbyAddress = 0x1992C0;
constexpr uintptr_t kFindTargetInRangeAddress = 0x199150;
constexpr uintptr_t kFightAddress = 0x198610;
constexpr uintptr_t kFightWhileMarchingAddress = 0x198A70;
constexpr uint8_t kFightCode[] = {0x55, 0x8B, 0xEC, 0x53, 0x56, 0x57, 0x8B, 0xF9};
constexpr size_t kReplacedFightCodeSize = 5;
constexpr uint8_t kFightWhileMarchingCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x24};
constexpr size_t kReplacedMarchingCodeSize = 6;
constexpr uintptr_t kAttackVtableEntryAddress = 0xC5C3A0;
constexpr uintptr_t kAttackAddress = 0x18A750;
constexpr uintptr_t kGetDistanceAddress = 0x18B0C0;
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr uintptr_t kTeamByPlayerAddress = 0xEDCD0C;
constexpr uintptr_t kManagersPointerAddress = 0x10540D0;
constexpr uintptr_t kProjectileKindsAddress = 0xC00640;

constexpr size_t kRulesOffset = 0x04;
constexpr size_t kPositionOffset = 0x18;
constexpr size_t kSettlerTypeOffset = 0x0C;
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;
constexpr size_t kEffectManagerOffset = 0x24;
constexpr size_t kAddEffectVtableIndex = 4;
constexpr size_t kAddProjectileVtableIndex = 6;
constexpr int kTicksUntilSpellLeaves = 15;
// The medic looks for soldiers to heal on this many tiles around him.
constexpr int kHealingRange = 2;

// What the game knows about how a kind of soldier chooses and reaches its targets.
struct FightingRules {
    void* mayAttack;
    void* isTargetValid;
    void* findTargetNearby;
    void* findDistantTarget;
    int32_t attackKind;
    uint32_t targets;
    int32_t unknown;
    int32_t minimumRange;
    int32_t maximumRange;
    std::array<int32_t, 16> searchRangeAndWeights;
};
static_assert(sizeof(FightingRules) == 100);

struct ProjectileKind {
    int32_t picture;
    float startHeight;
    float arc;
    float ticksPerPixel;
    // The distance from the middle of both soldiers where the flight starts and ends.
    float gap;
    void* chooseDirection;
    int32_t movement;
};

// The sun has pictures for one direction only, like this shot of the game; an arrow has sixteen.
constexpr int kSunShotKind = 4;
constexpr float kSpellStartHeight = -36.0F;
constexpr float kSpellTicksPerPixel = 0.07F;
constexpr float kSpellGap = 8.0F;
// Plays the frames of the picture one after the other during the flight.
constexpr int32_t kAnimatedMovement = 10;

using FightFunction = void(__fastcall*)(void* behaviour, void*, void* settler, uint32_t time, uint32_t flags);
using IsTargetValidFunction = uint32_t(__fastcall*)(void* behaviour, void*, void* settler, int target);
using FindTargetFunction = int(__fastcall*)(void* behaviour, void*, void* settler);
using AttackFunction = void(__fastcall*)(void* behaviour, void*, void* settler, int target, int attackKind);
using GetDistanceFunction = int(__fastcall*)(int32_t from, int32_t to);
using AddEffectFunction = int(__fastcall*)(void* effects, void*, int picture, int sound, int x, int y, int delay,
                                           int duration, int isRepeated);
using AddProjectileFunction = int(__fastcall*)(void* effects, void*, int kind, int32_t from, int32_t to, int delay,
                                               int moveX, int moveY);

uint8_t* imageBase = nullptr;
FindSpellsCallback findSpells = nullptr;
FightFunction fight = nullptr;
FightFunction fightWhileMarching = nullptr;
FightingRules spellRules{};
// The game finds a projectile's kind by its number, so ours lies at a multiple of the size from the game's list.
std::array<uint8_t, 2 * sizeof(ProjectileKind)> projectileKindMemory{};

template <typename Function>
Function getGameFunction(uintptr_t address) {
    return reinterpret_cast<Function>(imageBase + address);
}

int getPlayer(const void* object) {
    return readField<uint8_t>(object, kOwnerAndRaceOffset) >> kOwnerShift;
}

const SoldierSpells* findSpellsOf(const void* settler) {
    return findSpells(getPlayer(settler), readField<uint16_t>(settler, kSettlerTypeOffset));
}

const void* findObject(int objectNumber) {
    return readField<const void*>(imageBase + kObjectTableAddress, objectNumber * sizeof(void*));
}

bool isFriend(const void* settler, const void* target) {
    const auto getTeam = [](const void* object) {
        return readField<int32_t>(imageBase + kTeamByPlayerAddress, getPlayer(object) * sizeof(int32_t));
    };
    return getTeam(settler) == getTeam(target);
}

int getDistance(const void* settler, const void* target) {
    return getGameFunction<GetDistanceFunction>(kGetDistanceAddress)(readField<int32_t>(settler, kPositionOffset),
                                                                     readField<int32_t>(target, kPositionOffset));
}

// The game would also heal soldiers that are still far away.
uint32_t __fastcall isSpellTargetValid(void* behaviour, void* unusedEdx, void* settler, int targetNumber) {
    const void* target = findObject(targetNumber);
    if (target != nullptr && isFriend(settler, target) && getDistance(settler, target) > kHealingRange) {
        return 0;
    }
    return getGameFunction<IsTargetValidFunction>(kIsMedicTargetValidAddress)(behaviour, unusedEdx, settler,
                                                                              targetNumber);
}

int __fastcall findSpellTarget(void* behaviour, void* unusedEdx, void* settler) {
    const int target =
        getGameFunction<FindTargetFunction>(kFindMedicTargetNearbyAddress)(behaviour, unusedEdx, settler);
    return target > 0
               ? target
               : getGameFunction<FindTargetFunction>(kFindTargetInRangeAddress)(behaviour, unusedEdx, settler);
}

// Saves only know the game's own rules, so ours are in place only while a soldier decides what to do.
void fightWithSpells(FightFunction originalFight, void* behaviour, void* settler, uint32_t time, uint32_t flags) {
    void* const medicRules = imageBase + kMedicRulesAddress;
    const bool isMedic = readField<void*>(behaviour, kRulesOffset) == medicRules;
    const SoldierSpells* spells = isMedic ? findSpellsOf(settler) : nullptr;
    if (spells != nullptr) {
        spellRules.maximumRange = spells->maximumRange;
        writeField(behaviour, kRulesOffset, static_cast<void*>(&spellRules));
    }
    originalFight(behaviour, nullptr, settler, time, flags);
    if (spells != nullptr && readField<void*>(behaviour, kRulesOffset) == &spellRules) {
        writeField(behaviour, kRulesOffset, medicRules);
    }
}

void __fastcall fightWithCustomRace(void* behaviour, void*, void* settler, uint32_t time, uint32_t flags) {
    fightWithSpells(fight, behaviour, settler, time, flags);
}

void __fastcall fightWhileMarchingWithCustomRace(void* behaviour, void*, void* settler, uint32_t time,
                                                 uint32_t flags) {
    fightWithSpells(fightWhileMarching, behaviour, settler, time, flags);
}

int getSpellKindNumber() {
    const auto distance = reinterpret_cast<intptr_t>(projectileKindMemory.data()) -
                          reinterpret_cast<intptr_t>(imageBase + kProjectileKindsAddress);
    constexpr auto kKindSize = static_cast<intptr_t>(sizeof(ProjectileKind));
    const intptr_t number = distance / kKindSize;
    return static_cast<int>(distance > 0 ? number + 1 : number);
}

int prepareSpellKind(int picture) {
    const uint8_t* gameKinds = imageBase + kProjectileKindsAddress;
    auto kind = readField<ProjectileKind>(gameKinds, kSunShotKind * sizeof(ProjectileKind));
    kind.picture = picture;
    kind.startHeight = kSpellStartHeight;
    kind.arc = 0.0F;
    kind.ticksPerPixel = kSpellTicksPerPixel;
    kind.gap = kSpellGap;
    kind.movement = kAnimatedMovement;
    const int kindNumber = getSpellKindNumber();
    const size_t place = gameKinds + kindNumber * static_cast<int>(sizeof(ProjectileKind)) - projectileKindMemory.data();
    writeField(projectileKindMemory.data(), place, kind);
    return kindNumber;
}

class EffectManager {
public:
    EffectManager() {
        const void* managers = readField<const void*>(imageBase, kManagersPointerAddress);
        effects_ = readField<void*>(managers, kEffectManagerOffset);
    }

    void addAt(const void* target, int picture, int delay) const {
        const auto position = readField<int32_t>(target, kPositionOffset);
        getFunction<AddEffectFunction>(kAddEffectVtableIndex)(effects_, nullptr, picture, 0, position & 0xFFFF,
                                                              position >> 16, delay, 0, 0);
    }

    // Returns the time until it arrives.
    int addProjectile(const void* from, const void* to, int kind) const {
        return getFunction<AddProjectileFunction>(kAddProjectileVtableIndex)(
            effects_, nullptr, kind, readField<int32_t>(from, kPositionOffset), readField<int32_t>(to, kPositionOffset),
            kTicksUntilSpellLeaves, 0, 0);
    }

private:
    template <typename Function>
    Function getFunction(size_t index) const {
        return readField<Function>(readField<const void*>(effects_, 0), index * sizeof(void*));
    }

    void* effects_;
};

void showSpell(const void* settler, const void* target, const SoldierSpells& spells) {
    const EffectManager effects;
    if (isFriend(settler, target)) {
        effects.addAt(target, spells.healPicture, kTicksUntilSpellLeaves);
    } else {
        const int arrivalDelay = effects.addProjectile(settler, target, prepareSpellKind(spells.projectilePicture));
        effects.addAt(target, spells.hitPicture, arrivalDelay);
    }
}

void __fastcall attackWithCustomRace(void* behaviour, void* unusedEdx, void* settler, int targetNumber,
                                     int attackKind) {
    getGameFunction<AttackFunction>(kAttackAddress)(behaviour, unusedEdx, settler, targetNumber, attackKind);
    const SoldierSpells* spells = findSpellsOf(settler);
    const void* target = findObject(targetNumber);
    if (spells != nullptr && target != nullptr) {
        showSpell(settler, target, *spells);
    }
}

FightingRules createSpellRules() {
    auto rules = readField<FightingRules>(imageBase, kMedicRulesAddress);
    rules.isTargetValid = &isSpellTargetValid;
    rules.findTargetNearby = &findSpellTarget;
    return rules;
}

FightFunction replaceFight(uintptr_t address, size_t replacedSize, FightFunction handler) {
    const auto original = reinterpret_cast<FightFunction>(createTrampoline(imageBase + address, replacedSize));
    const bool isReplaced =
        original != nullptr &&
        replaceWithJump(imageBase + address, replacedSize, reinterpret_cast<const void*>(handler));
    return isReplaced ? original : nullptr;
}

}  // namespace

bool isSpellCodeSupported(const uint8_t* gameImageBase) {
    return hasBytes(gameImageBase + kFightAddress, kFightCode, sizeof(kFightCode)) &&
           hasBytes(gameImageBase + kFightWhileMarchingAddress, kFightWhileMarchingCode,
                    sizeof(kFightWhileMarchingCode)) &&
           isReadable(gameImageBase + kMedicRulesAddress, sizeof(FightingRules)) &&
           readField<const uint8_t*>(gameImageBase + kMedicRulesAddress, offsetof(FightingRules, isTargetValid)) ==
               gameImageBase + kIsMedicTargetValidAddress &&
           isReadable(gameImageBase + kAttackVtableEntryAddress, sizeof(void*)) &&
           readField<const uint8_t*>(gameImageBase, kAttackVtableEntryAddress) == gameImageBase + kAttackAddress;
}

bool installSpellHooks(uint8_t* gameImageBase, FindSpellsCallback findSpellsCallback) {
    imageBase = gameImageBase;
    findSpells = findSpellsCallback;
    spellRules = createSpellRules();
    fight = replaceFight(kFightAddress, kReplacedFightCodeSize, &fightWithCustomRace);
    fightWhileMarching =
        replaceFight(kFightWhileMarchingAddress, kReplacedMarchingCodeSize, &fightWhileMarchingWithCustomRace);
    const AttackFunction attack = &attackWithCustomRace;
    return fight != nullptr && fightWhileMarching != nullptr &&
           writeProtected(gameImageBase + kAttackVtableEntryAddress, &attack, sizeof(attack));
}
