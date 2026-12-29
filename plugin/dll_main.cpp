#include <windows.h>

#include <string>

#include "custom_races.h"

namespace {

std::wstring getModuleDirectory(HMODULE module) {
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(module, path, MAX_PATH);
    const std::wstring fullPath(path);
    return fullPath.substr(0, fullPath.find_last_of(L'\\'));
}

// The hook points into this module, so it must stay loaded even if the sound library releases it.
void keepModuleLoaded(HMODULE module) {
    HMODULE pinnedModule = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       reinterpret_cast<LPCWSTR>(module), &pinnedModule);
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        keepModuleLoaded(module);
        auto gameImageBase = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        startCustomRaces(gameImageBase, getModuleDirectory(module) + L"\\CustomRaces");
    }
    return TRUE;
}
