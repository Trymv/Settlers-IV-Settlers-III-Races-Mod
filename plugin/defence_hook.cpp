#include "defence_hook.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <vector>

#include "code_patch.h"
#include "local_player.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.

// The part of a computer player that looks after its towers; the game calls it again and again.
constexpr uintptr_t kManTowersEntryAddress = 0xC2B2E8;
constexpr uintptr_t kManTowersAddress = 0x32930;
constexpr uintptr_t kSendOrderAddress = 0x1A7990;
constexpr uint8_t kSendOrderCode[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
constexpr uintptr_t kTryBuildingSiteAddress = 0x13E4E0;
constexpr uint8_t kTryBuildingSiteCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x44};
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr int kObjectCount = 0x10000;
constexpr uintptr_t kTeamByPlayerAddress = 0xEDCD0C;
constexpr uintptr_t kTowerRoleVtableAddress = 0xC58F8C;
constexpr uintptr_t kSoldierInTowerVtableAddress = 0xC5C584;

constexpr size_t kSectorOffset = 0x24;
constexpr size_t kPlayerAiOffset = 0x04;
constexpr size_t kPlayerNumberOffset = 0x0C;

constexpr size_t kNumberOffset = 0x08;
constexpr size_t kClassOffset = 0x0A;
constexpr size_t kTypeOffset = 0x0C;
constexpr size_t kPositionOffset = 0x18;
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;
constexpr size_t kBuildingRoleOffset = 0x50;
constexpr size_t kSettlerRoleOffset = 0x58;
constexpr uint8_t kSettlerClass = 1;
constexpr uint8_t kBuildingClass = 8;

constexpr size_t kBuildingInfoOffset = 0x178;
constexpr size_t kWantedBowmenOffset = 0x180;
constexpr size_t kWantedSwordsmenOffset = 0x181;
constexpr size_t kSwordsmanPlacesOffset = 0xDD;
constexpr size_t kBowmanPlacesOffset = 0xDE;

constexpr int kBuildOrder = 0x13A1;
constexpr int kFillTowerOrder = 0x13A7;
constexpr int kAllSoldiers = -1;
constexpr int kOnlyTry = 0;

constexpr int kSmallTower = 46;
constexpr int kBigTower = 47;
constexpr int kCastle = 48;
constexpr int kFirstSoldier = 29;
constexpr int kLastSoldier = 44;

constexpr int kPlayerCount = 9;
constexpr uint32_t kTicksBetweenPlans = 400;
constexpr int kTowersSideBySide = 3;
constexpr int kSoldiersNeededToBuild = 40;
// Leaves an army that can still attack and defend.
constexpr int kSoldiersNeededToFill = 25;
constexpr int kLargestDistanceToNeighbour = 20;

using ManTowersFunction = uint32_t(__fastcall*)(void* agent, void*, uint32_t time, uint32_t value);
using SendOrderFunction = void(__stdcall*)(int order, int firstValue, int secondValue, int playerNumber);
using TryBuildingSiteFunction = int(__stdcall*)(int x, int y, int playerNumber, int building, int mode);

struct Tile {
    int x;
    int y;
};

struct MilitaryBuilding {
    const uint8_t* object;
    int type;
    Tile tile;
    bool isFinished;
};

// What a computer player knows before it decides about its defence.
struct Situation {
    int freeSoldierCount = 0;
    std::vector<MilitaryBuilding> ownBuildings;
    std::vector<Tile> enemyBuildings;
};

uint8_t* imageBase = nullptr;
ManTowersFunction originalManTowers = nullptr;
std::array<uint32_t, kPlayerCount> lastPlanTimes{};

template <typename Function>
Function getGameFunction(uintptr_t address) {
    return reinterpret_cast<Function>(imageBase + address);
}

void sendOrder(int order, int firstValue, int secondValue, int playerNumber) {
    getGameFunction<SendOrderFunction>(kSendOrderAddress)(order, firstValue, secondValue, playerNumber);
}

int getPlayer(const uint8_t* object) {
    return object[kOwnerAndRaceOffset] >> kOwnerShift;
}

int getTeam(int playerNumber) {
    return readField<int32_t>(imageBase + kTeamByPlayerAddress, playerNumber * sizeof(int32_t));
}

Tile getTile(const uint8_t* object) {
    const auto position = readField<int32_t>(object, kPositionOffset);
    return {position & 0xFFFF, position >> 16};
}

// Steps between two tiles; the map's rows are shifted, so one diagonal counts as a single step.
int getDistance(const Tile& from, const Tile& to) {
    const int columns = to.x - from.x;
    const int rows = to.y - from.y;
    const bool isAlongShift = (columns >= 0) == (rows >= 0);
    return isAlongShift ? std::max(std::abs(columns), std::abs(rows)) : std::abs(columns) + std::abs(rows);
}

bool hasVtable(const void* role, uintptr_t vtableAddress) {
    return role != nullptr && readField<const uint8_t*>(role, 0) == imageBase + vtableAddress;
}

bool isFreeSoldier(const uint8_t* settler) {
    const int type = readField<uint16_t>(settler, kTypeOffset);
    return type >= kFirstSoldier && type <= kLastSoldier &&
           !hasVtable(readField<const void*>(settler, kSettlerRoleOffset), kSoldierInTowerVtableAddress);
}

bool isMilitary(int building) {
    return building >= kSmallTower && building <= kCastle;
}

void noteBuilding(const uint8_t* building, int playerNumber, Situation& situation) {
    const int type = readField<uint16_t>(building, kTypeOffset);
    if (!isMilitary(type)) {
        return;
    }
    const int owner = getPlayer(building);
    if (owner == playerNumber) {
        const bool isFinished =
            hasVtable(readField<const void*>(building, kBuildingRoleOffset), kTowerRoleVtableAddress);
        situation.ownBuildings.push_back({building, type, getTile(building), isFinished});
    } else if (getTeam(owner) != getTeam(playerNumber)) {
        situation.enemyBuildings.push_back(getTile(building));
    }
}

Situation examineMap(int playerNumber) {
    Situation situation;
    const auto objects = reinterpret_cast<const uint8_t* const*>(imageBase + kObjectTableAddress);
    for (int i = 1; i < kObjectCount; ++i) {
        const uint8_t* object = objects[i];
        if (object != nullptr && object[kClassOffset] == kBuildingClass) {
            noteBuilding(object, playerNumber, situation);
        } else if (object != nullptr && object[kClassOffset] == kSettlerClass && getPlayer(object) == playerNumber) {
            situation.freeSoldierCount += isFreeSoldier(object) ? 1 : 0;
        }
    }
    return situation;
}

int getDistanceToEnemy(const Situation& situation, const Tile& tile) {
    int distance = INT32_MAX;
    for (const Tile& enemyTile : situation.enemyBuildings) {
        distance = std::min(distance, getDistance(tile, enemyTile));
    }
    return distance;
}

// New towers join the first big one; without one, they guard the outpost that is nearest to the enemy.
const MilitaryBuilding* findNeighbour(const Situation& situation) {
    const auto isWorse = [&situation](const MilitaryBuilding& left, const MilitaryBuilding& right) {
        const bool isLeftBig = left.type == kBigTower;
        const bool isRightBig = right.type == kBigTower;
        return isLeftBig != isRightBig
                   ? isRightBig
                   : getDistanceToEnemy(situation, left.tile) > getDistanceToEnemy(situation, right.tile);
    };
    const auto neighbour = std::max_element(situation.ownBuildings.begin(), situation.ownBuildings.end(), isWorse);
    return neighbour == situation.ownBuildings.end() ? nullptr : &*neighbour;
}

bool canBuildTower(int playerNumber, const Tile& tile) {
    return tile.x >= 0 && tile.y >= 0 &&
           getGameFunction<TryBuildingSiteFunction>(kTryBuildingSiteAddress)(tile.x, tile.y, playerNumber, kBigTower,
                                                                             kOnlyTry) > 0;
}

std::optional<Tile> findNearestSite(int playerNumber, const Tile& neighbour) {
    std::optional<Tile> nearestSite;
    int nearestDistance = kLargestDistanceToNeighbour + 1;
    for (int rows = -kLargestDistanceToNeighbour; rows <= kLargestDistanceToNeighbour; ++rows) {
        for (int columns = -kLargestDistanceToNeighbour; columns <= kLargestDistanceToNeighbour; ++columns) {
            const Tile tile{neighbour.x + columns, neighbour.y + rows};
            const int distance = getDistance(neighbour, tile);
            if (distance < nearestDistance && canBuildTower(playerNumber, tile)) {
                nearestSite = tile;
                nearestDistance = distance;
            }
        }
    }
    return nearestSite;
}

// The next tower waits for the last one, so that the economy isn't overwhelmed.
bool needsTower(const Situation& situation) {
    int bigTowerCount = 0;
    bool isBuilding = false;
    for (const MilitaryBuilding& building : situation.ownBuildings) {
        bigTowerCount += building.type == kBigTower ? 1 : 0;
        isBuilding = isBuilding || (building.type == kBigTower && !building.isFinished);
    }
    return situation.freeSoldierCount >= kSoldiersNeededToBuild && !situation.enemyBuildings.empty() &&
           bigTowerCount < kTowersSideBySide && !isBuilding;
}

void buildNextTower(int playerNumber, const Situation& situation) {
    const MilitaryBuilding* neighbour = findNeighbour(situation);
    const auto site = neighbour == nullptr ? std::nullopt : findNearestSite(playerNumber, neighbour->tile);
    if (site.has_value()) {
        sendOrder(kBuildOrder, kBigTower, (site->y << 16) | site->x, playerNumber);
    }
}

bool hasEmptyPlaces(const uint8_t* tower) {
    const auto role = readField<const uint8_t*>(tower, kBuildingRoleOffset);
    const auto info = readField<const uint8_t*>(role, kBuildingInfoOffset);
    return role[kWantedBowmenOffset] < info[kBowmanPlacesOffset] ||
           role[kWantedSwordsmenOffset] < info[kSwordsmanPlacesOffset];
}

// One building at a time, because the soldiers of the last one have not left yet.
void fillNextTower(int playerNumber, const Situation& situation) {
    const auto tower = std::find_if(
        situation.ownBuildings.begin(), situation.ownBuildings.end(), [](const MilitaryBuilding& building) {
            return building.isFinished && building.type == kBigTower && hasEmptyPlaces(building.object);
        });
    if (situation.freeSoldierCount >= kSoldiersNeededToFill && tower != situation.ownBuildings.end()) {
        sendOrder(kFillTowerOrder, readField<uint16_t>(tower->object, kNumberOffset), kAllSoldiers, playerNumber);
    }
}

void planDefence(int playerNumber) {
    const Situation situation = examineMap(playerNumber);
    if (needsTower(situation)) {
        buildNextTower(playerNumber, situation);
    }
    fillNextTower(playerNumber, situation);
}

// The time starts again when another game is loaded.
bool isTimeToPlan(int playerNumber, uint32_t time) {
    uint32_t& lastPlanTime = lastPlanTimes[playerNumber];
    const bool isDue = time < lastPlanTime || time - lastPlanTime >= kTicksBetweenPlans;
    lastPlanTime = isDue ? time : lastPlanTime;
    return isDue;
}

uint32_t __fastcall manTowersWithDefence(void* agent, void* unusedEdx, uint32_t time, uint32_t value) {
    const void* sector = readField<const void*>(agent, kSectorOffset);
    const auto playerNumber =
        readField<int32_t>(readField<const void*>(sector, kPlayerAiOffset), kPlayerNumberOffset);
    const bool isComputer = playerNumber > 0 && playerNumber < kPlayerCount && playerNumber != getLocalPlayer(imageBase);
    if (isComputer && isTimeToPlan(playerNumber, time)) {
        planDefence(playerNumber);
    }
    return originalManTowers(agent, unusedEdx, time, value);
}

}  // namespace

bool isDefenceCodeSupported(const uint8_t* gameImageBase) {
    return hasBytes(gameImageBase + kSendOrderAddress, kSendOrderCode, sizeof(kSendOrderCode)) &&
           hasBytes(gameImageBase + kTryBuildingSiteAddress, kTryBuildingSiteCode, sizeof(kTryBuildingSiteCode)) &&
           isReadable(gameImageBase + kManTowersEntryAddress, sizeof(void*)) &&
           readField<const uint8_t*>(gameImageBase, kManTowersEntryAddress) == gameImageBase + kManTowersAddress;
}

bool installDefenceHook(uint8_t* gameImageBase) {
    imageBase = gameImageBase;
    originalManTowers = getGameFunction<ManTowersFunction>(kManTowersAddress);
    const ManTowersFunction handler = &manTowersWithDefence;
    return writeProtected(gameImageBase + kManTowersEntryAddress, &handler, sizeof(handler));
}
