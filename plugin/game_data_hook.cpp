#include "game_data_hook.h"

#include <algorithm>
#include <cstring>
#include <cwctype>

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kReadFileAddress = 0x23A800;
// Buildings, jobs, and the settlers of single and multiplayer games.
constexpr uintptr_t kReadFileCallAddresses[] = {0x137BC6, 0x1679BA, 0x183969, 0x18397D};
constexpr uintptr_t kAllocateAddress = 0x951B34;
constexpr uint8_t kAllocateCode[] = {0x55, 0x8B, 0xEC, 0x5D, 0xE9};
constexpr uintptr_t kReleaseAddress = 0x951E45;
constexpr uint8_t kReleaseCode[] = {0xE9, 0x7A, 0xF4, 0xFF, 0xFF};
constexpr char kRaceEnd[] = "</race>";

using ReadFileFunction = char*(__fastcall*)(const wchar_t* path, size_t* size);
using AllocateFunction = void*(__cdecl*)(size_t size);
using ReleaseFunction = void(__cdecl*)(void* memory);

ReadFileFunction readFile = nullptr;
AllocateFunction allocate = nullptr;
ReleaseFunction release = nullptr;
GameDataCallback onGameData = nullptr;

std::string getLowerCaseFileName(const std::wstring& path) {
    const std::wstring fileName = path.substr(path.find_last_of(L"/\\") + 1);
    std::string lowerCaseName(fileName.size(), '\0');
    std::transform(fileName.begin(), fileName.end(), lowerCaseName.begin(),
                   [](wchar_t character) { return static_cast<char>(std::towlower(character)); });
    return lowerCaseName;
}

// The game releases the text itself, so it has to come from the game's own memory.
char* copyToGameMemory(const std::string& text) {
    auto* copy = static_cast<char*>(allocate(text.size() + 1));
    std::memcpy(copy, text.c_str(), text.size() + 1);
    return copy;
}

char* __fastcall readFileWithAdditions(const wchar_t* path, size_t* size) {
    char* content = readFile(path, size);
    if (content == nullptr) {
        return content;
    }
    std::string text(content, *size);
    onGameData(getLowerCaseFileName(path), text);
    if (text.size() == *size) {
        return content;
    }
    release(content);
    *size = text.size();
    return copyToGameMemory(text);
}

}  // namespace

bool addToRace(std::string& text, const std::string& raceId, const std::string& entries) {
    const size_t raceStart = text.find('"' + raceId + '"');
    const size_t raceEnd = raceStart == std::string::npos ? raceStart : text.find(kRaceEnd, raceStart);
    if (raceEnd == std::string::npos) {
        return false;
    }
    text.insert(raceEnd, entries);
    return true;
}

bool isGameDataCodeSupported(const uint8_t* gameImageBase) {
    return std::all_of(std::begin(kReadFileCallAddresses), std::end(kReadFileCallAddresses),
                       [gameImageBase](uintptr_t address) {
                           return isCallTo(gameImageBase + address, gameImageBase + kReadFileAddress);
                       }) &&
           hasBytes(gameImageBase + kAllocateAddress, kAllocateCode, sizeof(kAllocateCode)) &&
           hasBytes(gameImageBase + kReleaseAddress, kReleaseCode, sizeof(kReleaseCode));
}

bool installGameDataHook(uint8_t* gameImageBase, GameDataCallback gameDataCallback) {
    readFile = reinterpret_cast<ReadFileFunction>(gameImageBase + kReadFileAddress);
    allocate = reinterpret_cast<AllocateFunction>(gameImageBase + kAllocateAddress);
    release = reinterpret_cast<ReleaseFunction>(gameImageBase + kReleaseAddress);
    onGameData = gameDataCallback;
    return std::all_of(std::begin(kReadFileCallAddresses), std::end(kReadFileCallAddresses),
                       [gameImageBase](uintptr_t address) {
                           return redirectCall(gameImageBase + address, &readFileWithAdditions);
                       });
}
