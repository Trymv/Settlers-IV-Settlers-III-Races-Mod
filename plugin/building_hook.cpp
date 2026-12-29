#include "building_hook.h"

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kGetGfxInfosAddress = 0x1367D0;
constexpr uintptr_t kBuildingVtableAddress = 0xC585E4;
constexpr int kGetGfxInfosVtableIndex = 5;
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr uintptr_t kHouseWorkerVtableAddress = 0xC5B8B0;
constexpr uintptr_t kMilitaryRoleVtableAddress = 0xC58F8C;
constexpr uintptr_t kMapSizeAddress = 0x1054138;
constexpr uintptr_t kObjectMapAddress = 0x11630DC;

constexpr size_t kObjectNumberOffset = 0x08;
constexpr size_t kObjectTypeOffset = 0x0A;
constexpr uint8_t kBuildingObjectType = 8;
constexpr size_t kJobOffset = 0x0C;
constexpr size_t kPositionOffset = 0x18;
constexpr size_t kOwnerAndRaceOffset = 0x20;
constexpr int kOwnerShift = 4;
constexpr uint8_t kRaceMask = 0x0F;
constexpr size_t kDoorPositionOffset = 0x44;
constexpr size_t kBuildingRoleOffset = 0x50;
constexpr size_t kRoleWorkerOffset = 0x08;
constexpr int kPositionYShift = 16;

// A tower's or castle's role knows its building record and the closed door: an unseen settler that attackers fight.
constexpr size_t kMilitaryRecordOffset = 0x178;
constexpr size_t kMilitaryDoorNumberOffset = 0x182;
constexpr size_t kRecordDoorXOffset = 0x28;
constexpr size_t kRecordDoorYOffset = 0x29;

// The game finds objects near a place through lists, one for each area of the map.
constexpr uintptr_t kAddToAreaAddress = 0x1BB330;
constexpr uint8_t kAddToAreaCode[] = {0x56, 0x8B, 0xF1, 0x57, 0x8B, 0xFA, 0xF6, 0x46, 0x0A, 0xDF};
constexpr uintptr_t kRemoveFromAreaAddress = 0x1BB440;

// "push esi; mov esi,ecx; jne +9" follows the first compare, whose address operand is relocated.
constexpr size_t kSignatureOffset = 7;
constexpr uint8_t kSignature[] = {0x56, 0x8B, 0xF1, 0x75, 0x09};

// Place in the building's constructor where it stores the door position that settlers use:
// "mov [edi+44h],eax; movsx ecx,byte ptr [edx+27h]".
constexpr uintptr_t kStoreDoorAddress = 0x135C95;
constexpr uint8_t kStoreDoorCode[] = {0x89, 0x47, 0x44, 0x0F, 0xBE, 0x4A, 0x27};

// The only call of the function that starts a building's smoke and similar effects.
constexpr uintptr_t kStartEffectAddress = 0x140DA0;
constexpr uintptr_t kStartEffectCallAddress = 0x186DCD;
constexpr size_t kRoleBuildingOffset = 0x06;
constexpr size_t kSmokeXOffset = 0x168;
constexpr size_t kSmokeYOffset = 0x16A;

// Place where a settler takes over position, direction and visibility of its next step from the job description.
constexpr uintptr_t kStartStepAddress = 0x186D75;
constexpr uint8_t kStartStepCode[] = {0x0F, 0xB7, 0x47, 0x0A, 0x66, 0x89, 0x43, 0x0E, 0x0F, 0xB7, 0x47, 0x0C, 0x66,
                                      0x89, 0x43, 0x10, 0x8A, 0x47, 0x06, 0x84, 0xC0, 0x78, 0x03, 0x88, 0x46, 0x40, 0x80, 0x7F, 0x14, 0x00, 0x74, 0x09, 0x81, 0x4E,
                                      0x14, 0x00, 0x01, 0x00, 0x00, 0xEB, 0x07, 0x81, 0x66, 0x14, 0xFF, 0xFE, 0xFF, 0xFF};
constexpr size_t kTaskTypeOffset = 0x04;
constexpr size_t kTaskDirectionOffset = 0x06;
constexpr size_t kTaskXOffset = 0x0A;
constexpr size_t kTaskYOffset = 0x0C;
constexpr size_t kTaskVisibilityOffset = 0x14;
constexpr uint8_t kWalkTaskType = 0;
constexpr size_t kSettlerFlagsOffset = 0x14;
constexpr uint32_t kVisibleFlag = 0x100;
constexpr size_t kSettlerDirectionOffset = 0x40;
constexpr size_t kSettlerTaskListOffset = 0x50;
constexpr size_t kSettlerRoleOffset = 0x58;
constexpr uint8_t kSettlerObjectType = 1;
constexpr size_t kWorkerStepXOffset = 0x0E;
constexpr size_t kWorkerStepYOffset = 0x10;
constexpr size_t kWorkerHomeOffset = 0x18;
constexpr size_t kWorkerBuildingOffset = 0x20;
constexpr size_t kWorkerPixelXOffset = 0x24;
constexpr size_t kWorkerPixelYOffset = 0x28;
constexpr int32_t kGameDecides = -1;
constexpr int kTileWidth = 24;
constexpr int kTileHeight = 12;
// Every row of tiles lies half a tile further left.
constexpr int kTileShiftPerRow = 12;

// The game's std::list: the list holds its end node and its size, and every node starts with the next one.
struct TaskNode {
    const TaskNode* next;
    const TaskNode* previous;
    uint8_t task[1];
};

struct TaskList {
    const TaskNode* end;
    uint32_t size;
};

using GetGfxInfosFunction = GameObjectPicture*(__fastcall*)(GameBuilding*, void*);
using AreaFunction = void(__fastcall*)(void* object, int32_t position);
using StartEffectFunction = void(__fastcall*)(void* role, void*, int effect);

uint8_t* imageBase = nullptr;
BuildingCallbacks callbacks{};
GetGfxInfosFunction originalGetGfxInfos = nullptr;
StartEffectFunction originalStartEffect = nullptr;
void* storeDoorReturnAddress = nullptr;
void* startStepReturnAddress = nullptr;

void* findObject(uint16_t objectNumber, uint8_t objectType) {
    void* object = reinterpret_cast<void* const*>(imageBase + kObjectTableAddress)[objectNumber];
    return object != nullptr && readField<uint8_t>(object, kObjectTypeOffset) == objectType ? object : nullptr;
}

// The number of the settler or building on each tile of the map.
uint16_t* findObjectOnTile(int32_t position) {
    const auto objectMap = readField<uint16_t*>(imageBase, kObjectMapAddress);
    const auto mapSize = readField<int32_t>(imageBase, kMapSizeAddress);
    const int32_t x = position & 0xFFFF;
    const int32_t y = position >> kPositionYShift;
    const bool isOnMap = objectMap != nullptr && y >= 0 && x < mapSize && y < mapSize;
    return isOnMap ? &objectMap[y * mapSize + x] : nullptr;
}

void* findWorkerRole(const void* worker) {
    void* role = worker == nullptr ? nullptr : readField<void*>(worker, kSettlerRoleOffset);
    const bool isHouseWorker =
        role != nullptr && readField<const uint8_t*>(role, 0) == imageBase + kHouseWorkerVtableAddress;
    return isHouseWorker ? role : nullptr;
}

// A worker occupies the door tile he moved in through for good. When that tile is the only way to a pile,
// carriers can't reach it any more, so he has to follow the door. A tile that is in use is tried again later.
void moveWorkerToDoor(const void* building) {
    const auto buildingRole = readField<const void*>(building, kBuildingRoleOffset);
    const auto workerNumber = buildingRole == nullptr ? uint16_t{0} : readField<uint16_t>(buildingRole, kRoleWorkerOffset);
    void* worker = workerNumber == 0 ? nullptr : findObject(workerNumber, kSettlerObjectType);
    void* workerRole = findWorkerRole(worker);
    if (workerRole == nullptr ||
        readField<uint16_t>(workerRole, kWorkerBuildingOffset) != readField<uint16_t>(building, kObjectNumberOffset)) {
        return;
    }
    const auto door = readField<int32_t>(building, kDoorPositionOffset);
    const auto home = readField<int32_t>(workerRole, kWorkerHomeOffset);
    uint16_t* homeTile = findObjectOnTile(home);
    uint16_t* doorTile = findObjectOnTile(door);
    const bool isAtHome = readField<int32_t>(worker, kPositionOffset) == home && homeTile != nullptr &&
                          *homeTile == workerNumber;
    if (home != door && isAtHome && doorTile != nullptr && *doorTile == 0) {
        *homeTile = 0;
        *doorTile = workerNumber;
        writeField(worker, kPositionOffset, door);
        writeField(workerRole, kWorkerHomeOffset, door);
    }
}

void writeDoor(GameBuilding* building, const PicturePosition& doorTile) {
    const auto position = readField<int32_t>(building, kPositionOffset);
    writeField(building, kDoorPositionOffset, position + doorTile.y * (1 << kPositionYShift) + doorTile.x);
}

bool moveDoor(GameBuilding* building, const BuildingKind& kind) {
    const PicturePosition* doorTile = callbacks.findDoor(kind);
    if (doorTile != nullptr) {
        writeDoor(building, *doorTile);
    }
    return doorTile != nullptr;
}

const void* findMilitaryRole(const void* building) {
    const auto role = readField<const void*>(building, kBuildingRoleOffset);
    const bool isMilitary =
        role != nullptr && readField<const uint8_t*>(role, 0) == imageBase + kMilitaryRoleVtableAddress;
    return isMilitary ? role : nullptr;
}

// A conquered building looks like those of its new owner, who may have no door of his own for it.
void restoreMilitaryDoor(GameBuilding* building, const void* role) {
    const auto record = readField<const void*>(role, kMilitaryRecordOffset);
    if (record != nullptr) {
        writeDoor(building, {readField<int8_t>(record, kRecordDoorXOffset), readField<int8_t>(record, kRecordDoorYOffset)});
    }
}

// A tile that is in use is tried again later.
void moveClosedDoor(const void* building, const void* role) {
    const auto doorNumber = readField<uint16_t>(role, kMilitaryDoorNumberOffset);
    void* closedDoor = doorNumber == 0 ? nullptr : findObject(doorNumber, kSettlerObjectType);
    if (closedDoor == nullptr) {
        return;
    }
    const auto oldPosition = readField<int32_t>(closedDoor, kPositionOffset);
    const auto newPosition = readField<int32_t>(building, kDoorPositionOffset);
    uint16_t* oldTile = findObjectOnTile(oldPosition);
    uint16_t* newTile = findObjectOnTile(newPosition);
    if (oldPosition != newPosition && oldTile != nullptr && *oldTile == doorNumber && newTile != nullptr && *newTile == 0) {
        reinterpret_cast<AreaFunction>(imageBase + kRemoveFromAreaAddress)(closedDoor, oldPosition);
        *oldTile = 0;
        *newTile = doorNumber;
        writeField(closedDoor, kPositionOffset, newPosition);
        reinterpret_cast<AreaFunction>(imageBase + kAddToAreaAddress)(closedDoor, newPosition);
    }
}

// Saved games keep the door a building was placed with, which may come from an older race pack.
void updateDoor(GameBuilding* building) {
    const bool hasCustomDoor = moveDoor(building, getBuildingKind(building));
    const void* militaryRole = findMilitaryRole(building);
    if (militaryRole != nullptr) {
        if (!hasCustomDoor) {
            restoreMilitaryDoor(building, militaryRole);
        }
        moveClosedDoor(building, militaryRole);
    } else if (hasCustomDoor) {
        moveWorkerToDoor(building);
    }
}

void __cdecl moveDoorOfNewBuilding(GameBuilding* building, int job) {
    BuildingKind kind = getBuildingKind(building);
    kind.job = job;
    moveDoor(building, kind);
}

// __fastcall with an unused second argument matches the register use of the game's __thiscall.
GameObjectPicture* __fastcall getGfxInfosWithCustomRace(GameBuilding* building, void* unusedEdx) {
    callbacks.beforePicture(getBuildingKind(building));
    GameObjectPicture* picture = originalGetGfxInfos(building, unusedEdx);
    updateDoor(building);
    callbacks.onPicture(getBuildingKind(building).playerNumber, readField<uint16_t>(building, kObjectNumberOffset),
                        *picture);
    return picture;
}

// Runs in the middle of the constructor, with the building in edi and its building number in ebx.
__declspec(naked) void storeDoorWithCustomRace() {
    __asm {
        mov [edi + 44h], eax
        pushad
        push ebx
        push edi
        call moveDoorOfNewBuilding
        add esp, 8
        popad
        movsx ecx, byte ptr [edx + 27h]
        jmp storeDoorReturnAddress
    }
}

void __fastcall startEffectWithCustomRace(void* role, void* unusedEdx, int effect) {
    originalStartEffect(role, unusedEdx, effect);
    const void* building = findBuilding(readField<uint16_t>(role, kRoleBuildingOffset));
    if (building != nullptr) {
        PicturePosition position{readField<int16_t>(role, kSmokeXOffset), readField<int16_t>(role, kSmokeYOffset)};
        callbacks.onSmoke(getBuildingKind(building), position);
        writeField(role, kSmokeXOffset, static_cast<int16_t>(position.x));
        writeField(role, kSmokeYOffset, static_cast<int16_t>(position.y));
    }
}

uint32_t getStepIndex(const TaskList& steps, const uint8_t* task) {
    uint32_t index = 0;
    const TaskNode* node = steps.end->next;
    while (node != steps.end && node->task != task) {
        node = node->next;
        ++index;
    }
    return index;
}

const WorkerStep* findCustomStep(const void* settler, const void* role, const uint8_t* task) {
    if (readField<const uint8_t*>(role, 0) != imageBase + kHouseWorkerVtableAddress) {
        return nullptr;
    }
    const void* building = findBuilding(readField<uint16_t>(role, kWorkerBuildingOffset));
    const auto steps = readField<const TaskList*>(settler, kSettlerTaskListOffset);
    if (building == nullptr || steps == nullptr) {
        return nullptr;
    }
    return callbacks.findWorkerStep(getBuildingKind(building), steps->size, getStepIndex(*steps, task));
}

// Only walking moves a worker, so any other step is moved to its place at once.
void placeWorker(void* role, const WorkerStep& step) {
    writeField(role, kWorkerPixelXOffset, static_cast<float>(kTileWidth * step.x - kTileShiftPerRow * step.y));
    writeField(role, kWorkerPixelYOffset, static_cast<float>(kTileHeight * step.y));
}

void setVisible(void* settler, bool isVisible) {
    const auto flags = readField<uint32_t>(settler, kSettlerFlagsOffset);
    writeField(settler, kSettlerFlagsOffset, isVisible ? flags | kVisibleFlag : flags & ~kVisibleFlag);
}

void __cdecl startStep(void* settler, void* role, const uint8_t* task) {
    WorkerStep step{readField<int16_t>(task, kTaskXOffset), readField<int16_t>(task, kTaskYOffset),
                    readField<int8_t>(task, kTaskDirectionOffset), kGameDecides};
    bool isVisible = readField<uint8_t>(task, kTaskVisibilityOffset) != 0;
    const WorkerStep* customStep = findCustomStep(settler, role, task);
    if (customStep != nullptr) {
        step = *customStep;
        if (readField<uint8_t>(task, kTaskTypeOffset) != kWalkTaskType) {
            placeWorker(role, step);
        }
    }
    writeField(role, kWorkerStepXOffset, static_cast<int16_t>(step.x));
    writeField(role, kWorkerStepYOffset, static_cast<int16_t>(step.y));
    if (step.visibility != kGameDecides) {
        isVisible = step.visibility > 0;
    }
    setVisible(settler, isVisible);
    if (step.direction >= 0) {
        writeField(settler, kSettlerDirectionOffset, static_cast<int8_t>(step.direction));
    }
}

// Runs with the settler in esi, its role in ebx and the step's description in edi.
__declspec(naked) void startStepWithCustomRace() {
    __asm {
        pushad
        push edi
        push ebx
        push esi
        call startStep
        add esp, 12
        popad
        jmp startStepReturnAddress
    }
}

void** getPictureVtableEntry(uint8_t* gameImageBase) {
    return reinterpret_cast<void**>(gameImageBase + kBuildingVtableAddress) + kGetGfxInfosVtableIndex;
}

}  // namespace

BuildingKind getBuildingKind(const void* building) {
    const auto ownerAndRace = readField<uint8_t>(building, kOwnerAndRaceOffset);
    return {ownerAndRace >> kOwnerShift, ownerAndRace & kRaceMask, readField<uint16_t>(building, kJobOffset)};
}

const void* findBuilding(uint16_t objectNumber) {
    return findObject(objectNumber, kBuildingObjectType);
}

int32_t getBuildingPosition(const void* building) {
    return readField<int32_t>(building, kPositionOffset);
}

PicturePosition getTile(int32_t position) {
    return {position & 0xFFFF, position >> kPositionYShift};
}

PicturePosition getMapPoint(int32_t position) {
    const PicturePosition tile = getTile(position);
    return {kTileWidth * tile.x - kTileShiftPerRow * tile.y, kTileHeight * tile.y};
}

bool isBuildingCodeSupported(uint8_t* gameImageBase) {
    const uint8_t* getGfxInfos = gameImageBase + kGetGfxInfosAddress;
    void* const* vtableEntry = getPictureVtableEntry(gameImageBase);
    return hasBytes(getGfxInfos + kSignatureOffset, kSignature, sizeof(kSignature)) &&
           isReadable(vtableEntry, sizeof(*vtableEntry)) && *vtableEntry == getGfxInfos &&
           hasBytes(gameImageBase + kStoreDoorAddress, kStoreDoorCode, sizeof(kStoreDoorCode)) &&
           hasBytes(gameImageBase + kAddToAreaAddress, kAddToAreaCode, sizeof(kAddToAreaCode)) &&
           hasBytes(gameImageBase + kRemoveFromAreaAddress, kAddToAreaCode, sizeof(kAddToAreaCode)) &&
           hasBytes(gameImageBase + kStartStepAddress, kStartStepCode, sizeof(kStartStepCode)) &&
           isCallTo(gameImageBase + kStartEffectCallAddress, gameImageBase + kStartEffectAddress);
}

bool installBuildingHooks(uint8_t* gameImageBase, const BuildingCallbacks& buildingCallbacks) {
    imageBase = gameImageBase;
    callbacks = buildingCallbacks;
    originalGetGfxInfos = reinterpret_cast<GetGfxInfosFunction>(gameImageBase + kGetGfxInfosAddress);
    originalStartEffect = reinterpret_cast<StartEffectFunction>(gameImageBase + kStartEffectAddress);
    uint8_t* storeDoor = gameImageBase + kStoreDoorAddress;
    uint8_t* startStepCode = gameImageBase + kStartStepAddress;
    storeDoorReturnAddress = storeDoor + sizeof(kStoreDoorCode);
    startStepReturnAddress = startStepCode + sizeof(kStartStepCode);
    void* pictureHook = reinterpret_cast<void*>(&getGfxInfosWithCustomRace);
    return replaceWithJump(storeDoor, sizeof(kStoreDoorCode), &storeDoorWithCustomRace) &&
           replaceWithJump(startStepCode, sizeof(kStartStepCode), &startStepWithCustomRace) &&
           redirectCall(gameImageBase + kStartEffectCallAddress, &startEffectWithCustomRace) &&
           writeProtected(getPictureVtableEntry(gameImageBase), &pictureHook, sizeof(pictureHook));
}
