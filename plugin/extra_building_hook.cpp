#include "extra_building_hook.h"

#include <algorithm>

#include "code_patch.h"
#include "local_player.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.

// Where a click in the building menu stores the building to place: "mov eax,[eax+0Ch]; mov [esi+10h],eax".
constexpr uintptr_t kStoreChosenBuildingAddress = 0xEA282;
constexpr uint8_t kStoreChosenBuildingCode[] = {0x8B, 0x40, 0x0C, 0x89, 0x46, 0x10};

// Where the building menu loads the building of a button to count and price it: "mov edi,[esi-0Dh]; xor edx,edx".
constexpr uintptr_t kCountMenuBuildingAddress = 0x13D610;
constexpr uint8_t kCountMenuBuildingCode[] = {0x8B, 0x7E, 0xF3, 0x33, 0xD2};

// These get the race in ecx and the building in edx.
constexpr uintptr_t kGetPanelPictureAddress = 0x9DA50;
constexpr uint8_t kGetPanelPictureCode[] = {0x55, 0x8B, 0xEC, 0x4A, 0x83, 0xFA, 0x51};
constexpr uintptr_t kGetBuildingNameAddress = 0x9EEF0;
// "push esi; mov esi,[text engine]", whose address operand is relocated.
constexpr uint8_t kGetBuildingNameCode[] = {0x56, 0x8B, 0x35};
constexpr size_t kGetBuildingNameCopiedSize = 7;
constexpr uintptr_t kGetDistributionPictureAddress = 0x9EB80;
constexpr uint8_t kGetDistributionPictureCode[] = {0x83, 0xC2, 0xFD, 0x83, 0xFA, 0x4F};

constexpr uintptr_t kTextEngineVtableEntryAddress = 0xC57DDC;
constexpr uintptr_t kGetTextAddress = 0x129EB0;

constexpr uintptr_t kGraphicsManagerPointerAddress = 0xE94814;
constexpr size_t kPictureTablesOffset = 0x63C;
constexpr size_t kPictureTableSize = 8;
constexpr size_t kPaletteTablesOffset = 0x2CC;
constexpr size_t kFirstEntryOffset = 0x14;

using GetTextFunction = const char*(__fastcall*)(void* engine, void*, int textNumber);

uint8_t* imageBase = nullptr;
ExtraBuildingCallbacks callbacks{};
GetTextFunction originalGetText = nullptr;
void* storeChosenBuildingReturnAddress = nullptr;
void* countMenuBuildingReturnAddress = nullptr;
void* originalGetPanelPicture = nullptr;
void* originalGetBuildingName = nullptr;
void* originalGetDistributionPicture = nullptr;

void shareTableEntry(uint8_t* table, int building, int replacedBuilding) {
    if (table != nullptr) {
        auto* entries = reinterpret_cast<void**>(table + kFirstEntryOffset);
        entries[building] = entries[replacedBuilding];
    }
}

int __cdecl chooseBuilding(int building) {
    return callbacks.chooseBuilding(getLocalPlayer(imageBase), building);
}

// Runs with the click's record in eax and the menu's state in esi.
__declspec(naked) void storeChosenBuildingWithCustomRace() {
    __asm {
        push ecx
        push edx
        push dword ptr [eax + 0Ch]
        call chooseBuilding
        add esp, 4
        pop edx
        pop ecx
        mov [esi + 10h], eax
        jmp storeChosenBuildingReturnAddress
    }
}

__declspec(naked) void countMenuBuildingWithCustomRace() {
    __asm {
        push eax
        push ecx
        push dword ptr [esi - 0Dh]
        call chooseBuilding
        add esp, 4
        mov edi, eax
        pop ecx
        pop eax
        xor edx, edx
        jmp countMenuBuildingReturnAddress
    }
}

int __cdecl findReplacedBuilding(int race, int building) {
    return callbacks.findReplacedBuilding(race, building);
}

int __cdecl findDistributionPicture(int race, int building) {
    return callbacks.findDistributionPicture(race, building);
}

__declspec(naked) void getPanelPictureWithCustomRace() {
    __asm {
        push ecx
        push edx
        push ecx
        call findReplacedBuilding
        add esp, 8
        mov edx, eax
        pop ecx
        jmp originalGetPanelPicture
    }
}

__declspec(naked) void getBuildingNameWithCustomRace() {
    __asm {
        push ecx
        push edx
        push ecx
        call findReplacedBuilding
        add esp, 8
        mov edx, eax
        pop ecx
        jmp originalGetBuildingName
    }
}

__declspec(naked) void getDistributionPictureWithCustomRace() {
    __asm {
        push edx
        push ecx
        call findDistributionPicture
        pop ecx
        pop edx
        test eax, eax
        je hasOriginalPicture
        ret
    hasOriginalPicture:
        jmp originalGetDistributionPicture
    }
}

const char* __fastcall getTextWithCustomRace(void* engine, void* unusedEdx, int textNumber) {
    const char* text = callbacks.findText(getLocalPlayer(imageBase), textNumber);
    return text != nullptr ? text : originalGetText(engine, unusedEdx, textNumber);
}

}  // namespace

void sharePictures(int race, int building) {
    const int replacedBuilding = callbacks.findReplacedBuilding(race, building);
    auto* manager = readField<uint8_t*>(imageBase, kGraphicsManagerPointerAddress);
    if (replacedBuilding != building && manager != nullptr) {
        shareTableEntry(readField<uint8_t*>(manager, kPictureTablesOffset + race * kPictureTableSize), building,
                        replacedBuilding);
        shareTableEntry(readField<uint8_t*>(manager, kPaletteTablesOffset + race * sizeof(void*)), building,
                        replacedBuilding);
    }
}

bool isExtraBuildingCodeSupported(uint8_t* gameImageBase) {
    const uint8_t* textEntry = gameImageBase + kTextEngineVtableEntryAddress;
    return hasBytes(gameImageBase + kStoreChosenBuildingAddress, kStoreChosenBuildingCode,
                    sizeof(kStoreChosenBuildingCode)) &&
           hasBytes(gameImageBase + kCountMenuBuildingAddress, kCountMenuBuildingCode,
                    sizeof(kCountMenuBuildingCode)) &&
           hasBytes(gameImageBase + kGetPanelPictureAddress, kGetPanelPictureCode, sizeof(kGetPanelPictureCode)) &&
           hasBytes(gameImageBase + kGetBuildingNameAddress, kGetBuildingNameCode, sizeof(kGetBuildingNameCode)) &&
           hasBytes(gameImageBase + kGetDistributionPictureAddress, kGetDistributionPictureCode,
                    sizeof(kGetDistributionPictureCode)) &&
           isReadable(textEntry, sizeof(void*)) &&
           readField<uint8_t*>(textEntry, 0) == gameImageBase + kGetTextAddress;
}

bool installExtraBuildingHooks(uint8_t* gameImageBase, const ExtraBuildingCallbacks& extraBuildingCallbacks) {
    imageBase = gameImageBase;
    callbacks = extraBuildingCallbacks;
    originalGetText = reinterpret_cast<GetTextFunction>(gameImageBase + kGetTextAddress);
    uint8_t* storeChosenBuilding = gameImageBase + kStoreChosenBuildingAddress;
    uint8_t* countMenuBuilding = gameImageBase + kCountMenuBuildingAddress;
    uint8_t* getPanelPicture = gameImageBase + kGetPanelPictureAddress;
    uint8_t* getBuildingName = gameImageBase + kGetBuildingNameAddress;
    uint8_t* getDistributionPicture = gameImageBase + kGetDistributionPictureAddress;
    storeChosenBuildingReturnAddress = storeChosenBuilding + sizeof(kStoreChosenBuildingCode);
    countMenuBuildingReturnAddress = countMenuBuilding + sizeof(kCountMenuBuildingCode);
    originalGetPanelPicture = createTrampoline(getPanelPicture, sizeof(kGetPanelPictureCode));
    originalGetBuildingName = createTrampoline(getBuildingName, kGetBuildingNameCopiedSize);
    originalGetDistributionPicture = createTrampoline(getDistributionPicture, sizeof(kGetDistributionPictureCode));
    void* textHook = reinterpret_cast<void*>(&getTextWithCustomRace);
    return originalGetPanelPicture != nullptr && originalGetBuildingName != nullptr &&
           originalGetDistributionPicture != nullptr &&
           replaceWithJump(storeChosenBuilding, sizeof(kStoreChosenBuildingCode), &storeChosenBuildingWithCustomRace) &&
           replaceWithJump(countMenuBuilding, sizeof(kCountMenuBuildingCode), &countMenuBuildingWithCustomRace) &&
           replaceWithJump(getPanelPicture, sizeof(kGetPanelPictureCode), &getPanelPictureWithCustomRace) &&
           replaceWithJump(getBuildingName, kGetBuildingNameCopiedSize, &getBuildingNameWithCustomRace) &&
           replaceWithJump(getDistributionPicture, sizeof(kGetDistributionPictureCode),
                           &getDistributionPictureWithCustomRace) &&
           writeProtected(gameImageBase + kTextEngineVtableEntryAddress, &textHook, sizeof(textHook));
}
