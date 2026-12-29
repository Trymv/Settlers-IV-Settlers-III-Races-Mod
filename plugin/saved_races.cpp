#include "saved_races.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace {

constexpr DWORD kMaxRaceNameLength = 64;
constexpr wchar_t kRecordedKey[] = L"IsRecorded";
constexpr char kUtf16ByteOrderMark[] = {'\xFF', '\xFE'};

std::wstring getPlayerKey(int playerNumber) {
    return L"Player" + std::to_wstring(playerNumber);
}

std::wstring getSectionName(const std::wstring& savePath) {
    std::wstring name = std::filesystem::path(savePath).stem().wstring();
    std::replace(name.begin(), name.end(), L'[', L'(');
    std::replace(name.begin(), name.end(), L']', L')');
    return name;
}

// Windows only keeps every letter of a save's name in lists that start with this mark.
void createListIfMissing(const std::wstring& listPath) {
    if (!std::filesystem::exists(listPath)) {
        std::ofstream(listPath, std::ios::binary).write(kUtf16ByteOrderMark, sizeof(kUtf16ByteOrderMark));
    }
}

}  // namespace

RaceNames readRaceNames(const std::wstring& listPath, const std::wstring& section) {
    RaceNames raceNames;
    for (int playerNumber = 1; playerNumber <= kMaxPlayerCount; ++playerNumber) {
        wchar_t raceName[kMaxRaceNameLength] = L"";
        GetPrivateProfileStringW(section.c_str(), getPlayerKey(playerNumber).c_str(), L"", raceName,
                                 kMaxRaceNameLength, listPath.c_str());
        raceNames[playerNumber] = raceName;
    }
    return raceNames;
}

void rememberRaces(const std::wstring& listPath, const std::wstring& savePath, const RaceNames& raceNames) {
    createListIfMissing(listPath);
    const std::wstring section = getSectionName(savePath);
    WritePrivateProfileStringW(section.c_str(), kRecordedKey, L"1", listPath.c_str());
    for (int playerNumber = 1; playerNumber <= kMaxPlayerCount; ++playerNumber) {
        WritePrivateProfileStringW(section.c_str(), getPlayerKey(playerNumber).c_str(),
                                   raceNames[playerNumber].c_str(), listPath.c_str());
    }
}

std::optional<RaceNames> recallRaces(const std::wstring& listPath, const std::wstring& savePath) {
    const std::wstring section = getSectionName(savePath);
    if (GetPrivateProfileIntW(section.c_str(), kRecordedKey, 0, listPath.c_str()) == 0) {
        return std::nullopt;
    }
    return readRaceNames(listPath, section);
}
