#include "building_rules_hook.h"

#include <array>
#include <unordered_map>

#include "code_patch.h"
#include "local_player.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kBuildingTableAddress = 0x109C600;
constexpr size_t kBuildingRecordSize = 0x32C;
constexpr int kBuildingsPerRace = 0x53;
constexpr size_t kStoneOffset = 2;
constexpr size_t kBoardsOffset = 3;
constexpr size_t kGoldOffset = 4;

// Instructions that add the building table's address to the place of a record in it. The table's address, which the
// program's start relocates, follows these bytes.
struct TableAccess {
    uintptr_t address;
    std::array<uint8_t, 2> code;
    size_t codeSize;

    size_t getSize() const { return codeSize + sizeof(uint32_t); }
};
constexpr TableAccess kStatisticsAccess{0xF8745, {0x05}, 1};
constexpr TableAccess kMenuAccess{0x13D684, {0x81, 0xC1}, 2};
constexpr TableAccess kMenuUpdateAccess{0x13D878, {0x81, 0xC2}, 2};
constexpr TableAccess kDemolitionAccess{0x14021F, {0x81, 0xC1}, 2};
constexpr TableAccess kLoadedSiteAccess{0x1419DD, {0x8D, 0x80}, 2};
constexpr TableAccess kNewSiteAccess{0x141A84, {0x8D, 0x80}, 2};
constexpr std::array kTableAccesses = {kStatisticsAccess, kMenuAccess,       kMenuUpdateAccess,
                                       kDemolitionAccess, kLoadedSiteAccess, kNewSiteAccess};

// "mov edi,[ebp+14h]; imul eax,edi,32Ch", after the game has chosen the ground that the race can build on.
constexpr uintptr_t kChooseGroundAddress = 0x13E5D7;
constexpr uint8_t kChooseGroundCode[] = {0x8B, 0x7D, 0x14, 0x69, 0xC7, 0x2C, 0x03, 0x00, 0x00};

constexpr uintptr_t kForesterTickEntryAddress = 0xC58E0C;
constexpr uintptr_t kForesterTickAddress = 0x14EF60;
constexpr uintptr_t kFindTreePlaceEntryAddress = 0xD64FD0;
constexpr uintptr_t kFindTreePlaceAddress = 0x14E1C0;
constexpr uintptr_t kFindMayanTreePlaceAddress = 0x14E260;
constexpr uintptr_t kChooseTreeCallAddress = 0x14F061;
constexpr uintptr_t kChooseTreeAddress = 0x1637D0;
constexpr int kMayanRace = 2;
constexpr int kNoPlayer = -1;

constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;

using BuildingRecord = std::array<uint8_t, kBuildingRecordSize>;
using TickFunction = void(__fastcall*)(void* role, void*, void* building);
using FindTreePlaceFunction = int(__cdecl*)(int x, int y, int flags);
using ChooseTreeFunction = int(__stdcall*)(int treeClass, int race, int ground);

uint8_t* imageBase = nullptr;
BuildingRulesCallbacks callbacks{};
// Building sites keep the address of their record, so a record never moves.
std::unordered_map<size_t, BuildingRecord> customRecords;
int workingForesterPlayer = kNoPlayer;

const void* continueStatistics = nullptr;
const void* continueMenu = nullptr;
const void* continueMenuUpdate = nullptr;
const void* continueDemolition = nullptr;
const void* continueLoadedSite = nullptr;
const void* continueNewSite = nullptr;
const void* continueChooseGround = nullptr;

int getPlayer(const void* object) {
    return readField<uint8_t>(object, kOwnerAndRaceOffset) >> kOwnerShift;
}

const uint8_t* createCustomRecord(size_t recordOffset, const BuildingCost& cost) {
    BuildingRecord& record = customRecords[recordOffset];
    // The game may have read its building data again since the last time.
    record = readField<BuildingRecord>(imageBase + kBuildingTableAddress, recordOffset);
    record[kStoneOffset] = static_cast<uint8_t>(cost.stone);
    record[kBoardsOffset] = static_cast<uint8_t>(cost.boards);
    record[kGoldOffset] = static_cast<uint8_t>(cost.gold);
    return record.data();
}

const uint8_t* __cdecl getBuildingRecord(int playerNumber, size_t recordOffset) {
    const auto building = static_cast<int>(recordOffset / kBuildingRecordSize) % kBuildingsPerRace;
    const BuildingCost* cost = callbacks.findCost(playerNumber, building);
    return cost == nullptr ? imageBase + kBuildingTableAddress + recordOffset : createCustomRecord(recordOffset, *cost);
}

const uint8_t* __cdecl getBuildingRecordForMenu(size_t recordOffset) {
    return getBuildingRecord(getLocalPlayer(imageBase), recordOffset);
}

const uint8_t* __cdecl getBuildingRecordOfObject(const void* building, size_t recordOffset) {
    return getBuildingRecord(getPlayer(building), recordOffset);
}

// After pushad, the saved eax, ecx and edx lie at these distances from the stack pointer.
__declspec(naked) void readCostForStatistics() {
    __asm {
        pushad
        push eax
        push dword ptr [ebp + 8]
        call getBuildingRecord
        add esp, 8
        mov [esp + 28], eax
        popad
        jmp continueStatistics
    }
}

__declspec(naked) void readCostForMenu() {
    __asm {
        pushad
        push ecx
        call getBuildingRecordForMenu
        add esp, 4
        mov [esp + 24], eax
        popad
        jmp continueMenu
    }
}

__declspec(naked) void readCostForMenuUpdate() {
    __asm {
        pushad
        push edx
        call getBuildingRecordForMenu
        add esp, 4
        mov [esp + 20], eax
        popad
        jmp continueMenuUpdate
    }
}

__declspec(naked) void readCostForDemolition() {
    __asm {
        pushad
        push ecx
        push esi
        call getBuildingRecordOfObject
        add esp, 8
        mov [esp + 24], eax
        popad
        jmp continueDemolition
    }
}

__declspec(naked) void readCostForLoadedSite() {
    __asm {
        pushad
        push eax
        push esi
        call getBuildingRecordOfObject
        add esp, 8
        mov [esp + 28], eax
        popad
        jmp continueLoadedSite
    }
}

__declspec(naked) void readCostForNewSite() {
    __asm {
        pushad
        push eax
        push edi
        call getBuildingRecordOfObject
        add esp, 8
        mov [esp + 28], eax
        popad
        jmp continueNewSite
    }
}

int __cdecl isDesertRace(int playerNumber) {
    return callbacks.isDesertRace(playerNumber) ? 1 : 0;
}

// The ground that the player can build on is a set of bits at [esp + 18h]; pushad moves it by 32 bytes.
__declspec(naked) void chooseGroundWithCustomRace() {
    __asm {
        pushad
        push dword ptr [ebp + 10h]
        call isDesertRace
        add esp, 4
        test eax, eax
        je hasChosenGround
        or dword ptr [esp + 32 + 18h], 10h
    hasChosenGround:
        popad
        mov edi, [ebp + 14h]
        imul eax, edi, 32Ch
        jmp continueChooseGround
    }
}

void __fastcall tickForesterWithCustomRace(void* role, void* unusedEdx, void* building) {
    workingForesterPlayer = getPlayer(building);
    reinterpret_cast<TickFunction>(imageBase + kForesterTickAddress)(role, unusedEdx, building);
    workingForesterPlayer = kNoPlayer;
}

int __cdecl findTreePlaceWithCustomRace(int x, int y, int flags) {
    const uintptr_t address =
        callbacks.isDesertRace(workingForesterPlayer) ? kFindMayanTreePlaceAddress : kFindTreePlaceAddress;
    return reinterpret_cast<FindTreePlaceFunction>(imageBase + address)(x, y, flags);
}

int __stdcall chooseTreeWithCustomRace(int treeClass, int race, int ground) {
    const int treeRace = callbacks.isDesertRace(workingForesterPlayer) ? kMayanRace : race;
    return reinterpret_cast<ChooseTreeFunction>(imageBase + kChooseTreeAddress)(treeClass, treeRace, ground);
}

bool isTableAccess(const uint8_t* gameImageBase, const TableAccess& access) {
    const uint8_t* code = gameImageBase + access.address;
    return hasBytes(code, access.code.data(), access.codeSize) && isReadable(code, access.getSize()) &&
           readField<const uint8_t*>(code, access.codeSize) == gameImageBase + kBuildingTableAddress;
}

bool holdsAddress(const uint8_t* gameImageBase, uintptr_t entryAddress, uintptr_t expectedAddress) {
    return isReadable(gameImageBase + entryAddress, sizeof(void*)) &&
           readField<const uint8_t*>(gameImageBase, entryAddress) == gameImageBase + expectedAddress;
}

bool replaceTableAccess(const TableAccess& access, const void* handler, const void*& continuation) {
    uint8_t* code = imageBase + access.address;
    continuation = code + access.getSize();
    return replaceWithJump(code, access.getSize(), handler);
}

bool replaceTableAccesses() {
    return replaceTableAccess(kStatisticsAccess, &readCostForStatistics, continueStatistics) &&
           replaceTableAccess(kMenuAccess, &readCostForMenu, continueMenu) &&
           replaceTableAccess(kMenuUpdateAccess, &readCostForMenuUpdate, continueMenuUpdate) &&
           replaceTableAccess(kDemolitionAccess, &readCostForDemolition, continueDemolition) &&
           replaceTableAccess(kLoadedSiteAccess, &readCostForLoadedSite, continueLoadedSite) &&
           replaceTableAccess(kNewSiteAccess, &readCostForNewSite, continueNewSite);
}

template <typename Function>
bool replaceEntry(uintptr_t entryAddress, Function handler) {
    return writeProtected(imageBase + entryAddress, &handler, sizeof(handler));
}

}  // namespace

bool isBuildingRulesCodeSupported(const uint8_t* gameImageBase) {
    bool areAccessesSupported = true;
    for (const TableAccess& access : kTableAccesses) {
        areAccessesSupported = areAccessesSupported && isTableAccess(gameImageBase, access);
    }
    return areAccessesSupported &&
           hasBytes(gameImageBase + kChooseGroundAddress, kChooseGroundCode, sizeof(kChooseGroundCode)) &&
           holdsAddress(gameImageBase, kForesterTickEntryAddress, kForesterTickAddress) &&
           holdsAddress(gameImageBase, kFindTreePlaceEntryAddress, kFindTreePlaceAddress) &&
           isCallTo(gameImageBase + kChooseTreeCallAddress, gameImageBase + kChooseTreeAddress);
}

bool installBuildingRulesHooks(uint8_t* gameImageBase, const BuildingRulesCallbacks& rulesCallbacks) {
    imageBase = gameImageBase;
    callbacks = rulesCallbacks;
    uint8_t* chooseGround = gameImageBase + kChooseGroundAddress;
    continueChooseGround = chooseGround + sizeof(kChooseGroundCode);
    return replaceTableAccesses() &&
           replaceWithJump(chooseGround, sizeof(kChooseGroundCode), &chooseGroundWithCustomRace) &&
           replaceEntry(kForesterTickEntryAddress, &tickForesterWithCustomRace) &&
           replaceEntry(kFindTreePlaceEntryAddress, &findTreePlaceWithCustomRace) &&
           redirectCall(gameImageBase + kChooseTreeCallAddress, reinterpret_cast<const void*>(&chooseTreeWithCustomRace));
}
