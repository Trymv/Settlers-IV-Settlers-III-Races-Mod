#include "combat_hook.h"

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kStrikeAddress = 0x189250;
constexpr uint8_t kStrikeCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
constexpr uintptr_t kSpecialStrikeAddress = 0x17FD80;
// "push ebp; mov ebp,esp; mov eax,[time]", whose address operand is relocated.
constexpr uint8_t kSpecialStrikeCode[] = {0x55, 0x8B, 0xEC, 0xA1};
constexpr size_t kSpecialStrikeCopiedSize = 8;
constexpr uintptr_t kStrikeFromTowerAddress = 0x18C200;
constexpr uint8_t kStrikeFromTowerCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C};
constexpr uintptr_t kReduceDamageAddress = 0x180020;
constexpr uint8_t kReduceDamageCode[] = {0x55, 0x8B, 0xEC, 0x8B, 0x55, 0x08};
constexpr uintptr_t kGameTimePointerAddress = 0xE938AC;
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;

constexpr size_t kSettlerTypeOffset = 0x0C;
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;
constexpr size_t kOwnNumberOffset = 0x12;
constexpr size_t kHealthOffset = 0x21;
constexpr int kBitsOfHealth = 8;
constexpr size_t kGuardDirectionOffset = 0x2E;

constexpr int kFirstSwordsman = 29;
constexpr int kLastSwordsman = 31;
constexpr int kSquadLeader = 44;
constexpr int kFirstBowman = 32;
constexpr int kLastBowman = 34;
constexpr int kFirstBlowgunWarrior = 41;
constexpr int kLastBlowgunWarrior = 43;
constexpr int kFirstBackpackCatapultist = 61;
constexpr int kLastBackpackCatapultist = 63;

using StrikeFunction = void(__fastcall*)(void* role, void*, void* attacker);
using ReduceDamageFunction = int(__fastcall*)(void* role, void*, int damage);

uint8_t* imageBase = nullptr;
CombatCallbacks callbacks{};
StrikeFunction originalStrike = nullptr;
StrikeFunction originalSpecialStrike = nullptr;
StrikeFunction originalStrikeFromTower = nullptr;
ReduceDamageFunction originalReduceDamage = nullptr;
const void* currentAttacker = nullptr;

bool isBetween(int value, int first, int last) {
    return value >= first && value <= last;
}

int getSettlerType(const void* settler) {
    return readField<uint16_t>(settler, kSettlerTypeOffset);
}

int getPlayer(const void* settler) {
    return readField<uint8_t>(settler, kOwnerAndRaceOffset) >> kOwnerShift;
}

bool isBowman(const void* settler) {
    return isBetween(getSettlerType(settler), kFirstBowman, kLastBowman);
}

bool isDistantAttacker(const void* settler) {
    const int type = getSettlerType(settler);
    return isBowman(settler) || isBetween(type, kFirstBlowgunWarrior, kLastBlowgunWarrior) ||
           isBetween(type, kFirstBackpackCatapultist, kLastBackpackCatapultist) ||
           callbacks.hasDistantAttack(getPlayer(settler), type);
}

bool hasShield(const void* settler) {
    const int type = getSettlerType(settler);
    return isBetween(type, kFirstSwordsman, kLastSwordsman) || type == kSquadLeader;
}

const void* findOwner(const void* role) {
    return readField<const void*>(imageBase + kObjectTableAddress,
                                  readField<uint16_t>(role, kOwnNumberOffset) * sizeof(void*));
}

// The last step of the MurmurHash3 function: neighbouring seeds give unrelated results.
uint32_t mixBits(uint32_t seed) {
    seed = (seed ^ seed >> 16) * 0x85EBCA6B;
    seed = (seed ^ seed >> 13) * 0xC2B2AE35;
    return seed ^ seed >> 16;
}

// These values are the same on all computers of a network game, unlike a random number. The time makes sure that
// a soldier whose health stays the same after a blocked hit can be hurt by the next one.
uint32_t getRoundingSeed(const void* role, const void* settler) {
    const uint32_t gameTime = *readField<const uint32_t*>(imageBase, kGameTimePointerAddress);
    const uint32_t soldier = static_cast<uint32_t>(readField<uint16_t>(role, kOwnNumberOffset)) << kBitsOfHealth |
                             readField<uint8_t>(settler, kHealthOffset);
    return mixBits(gameTime) ^ soldier;
}

int __fastcall reduceDamageWithShield(void* role, void* unusedEdx, int damage) {
    const int reducedDamage = originalReduceDamage(role, unusedEdx, damage);
    const void* victim = findOwner(role);
    const bool isShielded = kAreSwordsmenShielded && reducedDamage > 0 && currentAttacker != nullptr && victim != nullptr &&
                            hasShield(victim) && isDistantAttacker(currentAttacker);
    return isShielded ? removeThird(reducedDamage, getRoundingSeed(role, victim)) : reducedDamage;
}

// The game tells the victim only which player attacks, so the soldier is remembered here.
void strikeAsAttacker(StrikeFunction strike, void* role, void* attacker) {
    const void* previousAttacker = currentAttacker;
    currentAttacker = attacker;
    strike(role, nullptr, attacker);
    currentAttacker = previousAttacker;
}

void __fastcall strikeWithAttacker(void* role, void*, void* attacker) {
    strikeAsAttacker(originalStrike, role, attacker);
}

void __fastcall specialStrikeWithAttacker(void* role, void*, void* attacker) {
    strikeAsAttacker(originalSpecialStrike, role, attacker);
}

void turnGuard(void* role, const void* guard) {
    const int direction = callbacks.findGuardDirection(getPlayer(guard));
    if (direction != kUsualGuardDirection && isBowman(guard)) {
        writeField(role, kGuardDirectionOffset, static_cast<uint8_t>(direction));
    }
}

void __fastcall strikeFromTowerWithAttacker(void* role, void*, void* attacker) {
    turnGuard(role, attacker);
    strikeAsAttacker(originalStrikeFromTower, role, attacker);
}

template <typename Function>
bool replaceFunction(uintptr_t address, size_t copiedSize, Function handler, Function& original) {
    uint8_t* code = imageBase + address;
    original = reinterpret_cast<Function>(createTrampoline(code, copiedSize));
    return original != nullptr && replaceWithJump(code, copiedSize, reinterpret_cast<const void*>(handler));
}

}  // namespace

int removeThird(int damage, uint32_t roundingSeed) {
    const int roundingThirds = static_cast<int>(mixBits(roundingSeed) % 3);
    return (2 * damage + roundingThirds) / 3;
}

bool isCombatCodeSupported(const uint8_t* gameImageBase) {
    return hasBytes(gameImageBase + kStrikeAddress, kStrikeCode, sizeof(kStrikeCode)) &&
           hasBytes(gameImageBase + kSpecialStrikeAddress, kSpecialStrikeCode, sizeof(kSpecialStrikeCode)) &&
           hasBytes(gameImageBase + kStrikeFromTowerAddress, kStrikeFromTowerCode, sizeof(kStrikeFromTowerCode)) &&
           hasBytes(gameImageBase + kReduceDamageAddress, kReduceDamageCode, sizeof(kReduceDamageCode));
}

bool installCombatHooks(uint8_t* gameImageBase, const CombatCallbacks& combatCallbacks) {
    imageBase = gameImageBase;
    callbacks = combatCallbacks;
    return replaceFunction(kStrikeAddress, sizeof(kStrikeCode), &strikeWithAttacker, originalStrike) &&
           replaceFunction(kSpecialStrikeAddress, kSpecialStrikeCopiedSize, &specialStrikeWithAttacker,
                           originalSpecialStrike) &&
           replaceFunction(kStrikeFromTowerAddress, sizeof(kStrikeFromTowerCode), &strikeFromTowerWithAttacker,
                           originalStrikeFromTower) &&
           replaceFunction(kReduceDamageAddress, sizeof(kReduceDamageCode), &reduceDamageWithShield,
                           originalReduceDamage);
}
