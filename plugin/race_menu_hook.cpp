#include "race_menu_hook.h"

#include <algorithm>
#include <array>
#include <random>

#include "code_patch.h"
#include "local_slot_fix.h"
#include "race_choice.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kGameSettingsPointerAddress = 0xE968A0;
constexpr uintptr_t kAddedPlayerCountAddress = 0xE94828;

constexpr uintptr_t kChangeSettingAddress = 0x1A5270;
constexpr uintptr_t kChangeSettingReferenceAddress = 0x19DF45;
constexpr uintptr_t kCopyRaceToScreenAddress = 0x11CC5C;
constexpr uint8_t kCopyRaceToScreenCode[] = {0x8B, 0x84, 0x03, 0x24, 0xFF, 0xFF, 0xFF};
constexpr uintptr_t kDestroySettingsAddress = 0x106600;
constexpr uintptr_t kDestroySettingsCallAddress = 0x10E633;
constexpr uintptr_t kAddPlayerAddress = 0x109F80;
constexpr uintptr_t kAddPlayerCallAddress = 0xFE5AD;
constexpr uintptr_t kLoadGameAddress = 0xFE910;
constexpr uintptr_t kLoadGameCallAddress = 0xFDB6C;
constexpr uintptr_t kSaveGameAddress = 0xFEEF0;
constexpr uintptr_t kSaveGameCallAddress = 0x119394;
constexpr uintptr_t kDrawRandomRacesAddress = 0x11D390;
constexpr uint8_t kDrawRandomRacesCode[] = {0x80, 0xB9, 0x04, 0x42, 0x00, 0x00, 0x00};
constexpr uintptr_t kSymbolTableAddress = 0xBFD4C4;
constexpr uintptr_t kSymbolTableReferenceAddresses[] = {0x8A9E5, 0x8AED3};

constexpr size_t kRacesOffset = 0x18C;
constexpr size_t kPlayerCountOffset = 0x338;
constexpr size_t kExtensionsOffset = 0x228;
constexpr uint8_t kTrojanExtension = 1;
constexpr size_t kMayDrawRacesOffset = 0x4204;
constexpr size_t kRaceChangeAllowedOffset = 0x3C3;

constexpr int kMaxSlotCount = 8;
constexpr int kRaceSetting = 1;
constexpr int kStepBackward = 6;
constexpr int kMaxCustomRaceCount = 200;
// Romans, Vikings and Mayas; the Trojans came with an extension, and nobody can choose the Dark Tribe.
constexpr int kBasicRaceCount = 3;

struct SettingChange {
    int32_t slot;
    int32_t setting;
    int32_t step;
};

// The game's text type, which keeps up to seven letters inside itself.
struct GameText {
    union {
        wchar_t shortText[8];
        const wchar_t* longText;
    };
    uint32_t length;
    uint32_t capacity;
};

using DrawRandomRacesFunction = void(__fastcall*)(void* screen);
using ChangeSettingFunction = bool(__fastcall*)(void* handler, void*, SettingChange*);

uint8_t* imageBase = nullptr;
RaceMenuCallbacks callbacks{};
std::vector<int> baseRaces;
std::array<int, kMaxSlotCount> customRaceBySlot{};
std::array<int32_t, kOriginalChoiceCount + kMaxCustomRaceCount> symbolNumbers{};
ChangeSettingFunction originalChangeSetting = nullptr;
DrawRandomRacesFunction drawOriginalRaces = nullptr;
const void* storeRaceOnScreen = nullptr;
const void* originalDestroySettings = nullptr;
const void* originalAddPlayer = nullptr;
const void* originalLoadGame = nullptr;
const void* originalSaveGame = nullptr;

uint8_t* getGameSettings() {
    return readField<uint8_t*>(imageBase, kGameSettingsPointerAddress);
}

size_t getRaceOffset(int slot) {
    return kRacesOffset + sizeof(int32_t) * slot;
}

bool isCustomRaceOf(int slot, int race) {
    const int customRace = customRaceBySlot[slot];
    return customRace != kNoCustomRace && baseRaces[customRace] == race;
}

bool isRaceStep(const uint8_t* settings, const SettingChange& change) {
    return settings != nullptr && change.setting == kRaceSetting && change.slot >= 0 && change.slot < kMaxSlotCount &&
           readField<uint8_t>(settings, kRaceChangeAllowedOffset + change.slot) != 0;
}

// The game's own step does the rest: it tells the other computers and refreshes the screen.
bool __fastcall changeSettingWithCustomRaces(void* handler, void* unusedEdx, SettingChange* change) {
    uint8_t* settings = getGameSettings();
    if (isRaceStep(settings, *change)) {
        const int slot = change->slot;
        const int race = readField<int32_t>(settings, getRaceOffset(slot));
        const RaceChoice current{race, isCustomRaceOf(slot, race) ? customRaceBySlot[slot] : kNoCustomRace};
        const RaceChoice prepared = prepareRaceStep(current, change->step != kStepBackward, baseRaces);
        customRaceBySlot[slot] = prepared.customRace;
        writeField<int32_t>(settings, getRaceOffset(slot), prepared.race);
    }
    return originalChangeSetting(handler, unusedEdx, change);
}

int drawCustomRace(int originalRaceCount) {
    static std::mt19937 generator{std::random_device{}()};
    const int raceCount = originalRaceCount + static_cast<int>(baseRaces.size());
    return pickCustomRace(std::uniform_int_distribution(0, raceCount - 1)(generator), originalRaceCount);
}

void drawCustomRaces(uint8_t* settings) {
    const bool hasTrojans = (readField<uint8_t>(settings, kExtensionsOffset) & kTrojanExtension) != 0;
    const int slotCount = std::min(readField<int32_t>(settings, kPlayerCountOffset), kMaxSlotCount);
    for (int slot = 0; slot < slotCount; ++slot) {
        const bool isRandom = readField<int32_t>(settings, getRaceOffset(slot)) == kRandomRace;
        const int customRace = isRandom ? drawCustomRace(kBasicRaceCount + (hasTrojans ? 1 : 0)) : kNoCustomRace;
        if (customRace != kNoCustomRace) {
            customRaceBySlot[slot] = customRace;
            writeField<int32_t>(settings, getRaceOffset(slot), baseRaces[customRace]);
        }
    }
}

// The game then draws its own races for the players who are still random.
// Other computers of a network game wouldn't know about a custom race that nobody chose, so there it draws all.
void __fastcall drawRandomRaces(void* screen) {
    uint8_t* settings = getGameSettings();
    const bool mayDrawRaces = readField<uint8_t>(screen, kMayDrawRacesOffset) != 0;
    if (mayDrawRaces && settings != nullptr && !isConnected(imageBase)) {
        drawCustomRaces(settings);
    }
    drawOriginalRaces(screen);
}

int __cdecl getShownRace(int slot) {
    const int race = readField<int32_t>(getGameSettings(), getRaceOffset(slot));
    const bool isCustom = slot < kMaxSlotCount && isCustomRaceOf(slot, race);
    return isCustom ? kOriginalChoiceCount + customRaceBySlot[slot] : race;
}

// The screen is drawn right after the races are copied to it, so the custom race has to be in the copy already.
// The player's slot is in edi, and the race is expected in eax.
__declspec(naked) void copyRaceToScreen() {
    __asm {
        push ecx
        push edx
        push edi
        call getShownRace
        add esp, 4
        pop edx
        pop ecx
        jmp storeRaceOnScreen
    }
}

void __cdecl forgetChoices() {
    customRaceBySlot.fill(kNoCustomRace);
}

void __cdecl reportPlayer(int slot, int race) {
    const bool isCustom = slot >= 0 && slot < kMaxSlotCount && isCustomRaceOf(slot, race);
    callbacks.onPlayerAdded(readField<int32_t>(imageBase, kAddedPlayerCountAddress) + 1,
                            isCustom ? customRaceBySlot[slot] : kNoCustomRace);
}

std::wstring readText(const GameText& text) {
    const bool isShort = text.capacity < std::size(text.shortText);
    return {isShort ? text.shortText : text.longText, text.length};
}

void __cdecl reportSaveLoading(const GameText* path) {
    callbacks.onSaveLoading(readText(*path));
}

void __cdecl reportSaveWriting(const GameText* path) {
    callbacks.onSaveWriting(readText(*path));
}

__declspec(naked) void destroySettingsAndChoices() {
    __asm {
        pushad
        call forgetChoices
        popad
        jmp originalDestroySettings
    }
}

// The number of the player's slot in the menu is in edi, the race in ecx.
__declspec(naked) void addPlayerWithCustomRace() {
    __asm {
        pushad
        push ecx
        push edi
        call reportPlayer
        add esp, 8
        popad
        jmp originalAddPlayer
    }
}

// The path of the file is in ecx.
__declspec(naked) void loadGameWithCustomRaces() {
    __asm {
        pushad
        push ecx
        call reportSaveLoading
        add esp, 4
        popad
        jmp originalLoadGame
    }
}

__declspec(naked) void saveGameWithCustomRaces() {
    __asm {
        pushad
        push ecx
        call reportSaveWriting
        add esp, 4
        popad
        jmp originalSaveGame
    }
}

bool isPointerTo(const uint8_t* location, const uint8_t* expectedTarget) {
    return isReadable(location, sizeof(expectedTarget)) && readField<const uint8_t*>(location, 0) == expectedTarget;
}

bool writePointer(uint8_t* location, const void* target) {
    return writeProtected(location, &target, sizeof(target));
}

void fillSymbolNumbers() {
    for (size_t i = 0; i < symbolNumbers.size(); ++i) {
        symbolNumbers[i] = i < kOriginalChoiceCount
                               ? readField<int32_t>(imageBase, kSymbolTableAddress + sizeof(int32_t) * i)
                               : kFirstRaceSymbolNumber + static_cast<int32_t>(i) - kOriginalChoiceCount;
    }
}

}  // namespace

bool isRaceMenuCodeSupported(uint8_t* gameImageBase) {
    const auto isExpectedPointer = [gameImageBase](uintptr_t expectedTarget) {
        return [=](uintptr_t address) { return isPointerTo(gameImageBase + address, gameImageBase + expectedTarget); };
    };
    return isPointerTo(gameImageBase + kChangeSettingReferenceAddress, gameImageBase + kChangeSettingAddress) &&
           hasBytes(gameImageBase + kCopyRaceToScreenAddress, kCopyRaceToScreenCode, sizeof(kCopyRaceToScreenCode)) &&
           hasBytes(gameImageBase + kDrawRandomRacesAddress, kDrawRandomRacesCode, sizeof(kDrawRandomRacesCode)) &&
           std::all_of(std::begin(kSymbolTableReferenceAddresses), std::end(kSymbolTableReferenceAddresses),
                       isExpectedPointer(kSymbolTableAddress)) &&
           isCallTo(gameImageBase + kDestroySettingsCallAddress, gameImageBase + kDestroySettingsAddress) &&
           isCallTo(gameImageBase + kAddPlayerCallAddress, gameImageBase + kAddPlayerAddress) &&
           isCallTo(gameImageBase + kLoadGameCallAddress, gameImageBase + kLoadGameAddress) &&
           isCallTo(gameImageBase + kSaveGameCallAddress, gameImageBase + kSaveGameAddress);
}

bool installRaceMenuHooks(uint8_t* gameImageBase, const std::vector<int>& customBaseRaces,
                          const RaceMenuCallbacks& menuCallbacks) {
    imageBase = gameImageBase;
    callbacks = menuCallbacks;
    baseRaces.assign(customBaseRaces.begin(),
                     customBaseRaces.begin() + std::min<size_t>(customBaseRaces.size(), kMaxCustomRaceCount));
    forgetChoices();
    fillSymbolNumbers();
    originalChangeSetting = reinterpret_cast<ChangeSettingFunction>(gameImageBase + kChangeSettingAddress);
    drawOriginalRaces = reinterpret_cast<DrawRandomRacesFunction>(
        createTrampoline(gameImageBase + kDrawRandomRacesAddress, sizeof(kDrawRandomRacesCode)));
    storeRaceOnScreen = gameImageBase + kCopyRaceToScreenAddress + sizeof(kCopyRaceToScreenCode);
    originalDestroySettings = gameImageBase + kDestroySettingsAddress;
    originalAddPlayer = gameImageBase + kAddPlayerAddress;
    originalLoadGame = gameImageBase + kLoadGameAddress;
    originalSaveGame = gameImageBase + kSaveGameAddress;
    const auto pointTo = [gameImageBase](const void* target) {
        return [=](uintptr_t address) { return writePointer(gameImageBase + address, target); };
    };
    return drawOriginalRaces != nullptr &&
           replaceWithJump(gameImageBase + kDrawRandomRacesAddress, sizeof(kDrawRandomRacesCode), &drawRandomRaces) &&
           writePointer(gameImageBase + kChangeSettingReferenceAddress,
                        reinterpret_cast<const void*>(&changeSettingWithCustomRaces)) &&
           replaceWithJump(gameImageBase + kCopyRaceToScreenAddress, sizeof(kCopyRaceToScreenCode), &copyRaceToScreen) &&
           std::all_of(std::begin(kSymbolTableReferenceAddresses), std::end(kSymbolTableReferenceAddresses),
                       pointTo(symbolNumbers.data())) &&
           redirectCall(gameImageBase + kDestroySettingsCallAddress, &destroySettingsAndChoices) &&
           redirectCall(gameImageBase + kAddPlayerCallAddress, &addPlayerWithCustomRace) &&
           redirectCall(gameImageBase + kLoadGameCallAddress, &loadGameWithCustomRaces) &&
           redirectCall(gameImageBase + kSaveGameCallAddress, &saveGameWithCustomRaces);
}
