#include "statistics_hook.h"

#include "code_patch.h"
#include "race_choice.h"
#include "race_menu_hook.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
// Both places hold "push dword ptr [eax * 4 + symbol table]", with the race in eax.
constexpr uintptr_t kArmyPageAddress = 0x91492;
constexpr uintptr_t kArmyPageSymbolTableAddress = 0xC2D708;
constexpr uintptr_t kEconomyPageAddress = 0x928E4;
constexpr uintptr_t kEconomyPageSymbolTableAddress = 0xC2D988;
constexpr uint8_t kPushFromTableCode[] = {0xFF, 0x34, 0x85};
constexpr size_t kPushFromTableSize = sizeof(kPushFromTableCode) + sizeof(uint32_t);

FindCustomRaceFunction findCustomRaceOfPlayer = nullptr;
const int32_t* originalSymbolNumbers = nullptr;
const void* continueArmyPage = nullptr;
const void* continueEconomyPage = nullptr;

// Both of the game's tables hold the same numbers.
int __cdecl getSymbolNumber(int playerNumber, int race) {
    const int customRace = findCustomRaceOfPlayer(playerNumber);
    return customRace == kNoCustomRace ? originalSymbolNumbers[race] : kFirstRaceSymbolNumber + customRace;
}

// Pushes the symbol's number like the replaced instruction. The first push only makes room for it.
__declspec(naked) void pushSymbolOnArmyPage() {
    __asm {
        push eax
        pushad
        push eax
        push esi
        call getSymbolNumber
        add esp, 8
        mov [esp + 32], eax
        popad
        jmp continueArmyPage
    }
}

__declspec(naked) void pushSymbolOnEconomyPage() {
    __asm {
        push eax
        pushad
        push eax
        push ebx
        call getSymbolNumber
        add esp, 8
        mov [esp + 32], eax
        popad
        jmp continueEconomyPage
    }
}

bool isPushFromTable(const uint8_t* code, const uint8_t* expectedTable) {
    return hasBytes(code, kPushFromTableCode, sizeof(kPushFromTableCode)) &&
           readField<const uint8_t*>(code, sizeof(kPushFromTableCode)) == expectedTable;
}

}  // namespace

bool isStatisticsCodeSupported(uint8_t* gameImageBase) {
    return isPushFromTable(gameImageBase + kArmyPageAddress, gameImageBase + kArmyPageSymbolTableAddress) &&
           isPushFromTable(gameImageBase + kEconomyPageAddress, gameImageBase + kEconomyPageSymbolTableAddress);
}

bool installStatisticsHooks(uint8_t* gameImageBase, FindCustomRaceFunction findCustomRace) {
    findCustomRaceOfPlayer = findCustomRace;
    originalSymbolNumbers = reinterpret_cast<const int32_t*>(gameImageBase + kArmyPageSymbolTableAddress);
    continueArmyPage = gameImageBase + kArmyPageAddress + kPushFromTableSize;
    continueEconomyPage = gameImageBase + kEconomyPageAddress + kPushFromTableSize;
    return replaceWithJump(gameImageBase + kArmyPageAddress, kPushFromTableSize, &pushSymbolOnArmyPage) &&
           replaceWithJump(gameImageBase + kEconomyPageAddress, kPushFromTableSize, &pushSymbolOnEconomyPage);
}
