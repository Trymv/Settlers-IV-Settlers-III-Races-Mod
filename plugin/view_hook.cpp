#include "view_hook.h"

#include "code_patch.h"
#include "local_player.h"
#include "race_menu_hook.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.

constexpr uintptr_t kDrawPreviewAddress = 0x25ACF0;
constexpr uintptr_t kDrawPreviewCallAddress = 0xEE1A4;
constexpr size_t kPreviewPictureOffset = 0x0C;

constexpr uintptr_t kGetInterfacePictureAddress = 0x61C70;
constexpr uintptr_t kInterfacePictureVtableEntryAddress = 0xC2D280;
constexpr size_t kInterfaceFileOffset = 0xC98;
constexpr int kRomanSymbolNumber = 33;

using GetInterfacePictureFunction = void(__fastcall*)(void* manager, void*, PictureAndPalette*, int pictureIndex);

uint8_t* imageBase = nullptr;
ViewCallbacks callbacks{};
GetInterfacePictureFunction originalGetInterfacePicture = nullptr;
void* originalDrawPreview = nullptr;

void __cdecl replacePreview(uint8_t* preview) {
    callbacks.onPlacementPreview(getLocalPlayer(imageBase),
                                 *reinterpret_cast<PictureAndPalette*>(preview + kPreviewPictureOffset));
}

// Replaces the call of a function whose only argument is the preview's record.
__declspec(naked) void drawPreviewWithCustomRace() {
    __asm {
        pushad
        push dword ptr [esp + 36]
        call replacePreview
        add esp, 4
        popad
        jmp originalDrawPreview
    }
}

void __fastcall getInterfacePictureWithCustomRace(void* manager, void* unusedEdx, PictureAndPalette* picture,
                                                  int pictureIndex) {
    if (pictureIndex >= kFirstRaceSymbolNumber) {
        originalGetInterfacePicture(manager, unusedEdx, picture, kRomanSymbolNumber);
        callbacks.onRaceSymbol(pictureIndex - kFirstRaceSymbolNumber, *picture);
        return;
    }
    originalGetInterfacePicture(manager, unusedEdx, picture, pictureIndex);
    callbacks.onInterfacePicture(getLocalPlayer(imageBase), readField<int32_t>(manager, kInterfaceFileOffset), pictureIndex,
                                 *picture);
}

}  // namespace

bool isViewCodeSupported(uint8_t* gameImageBase) {
    const auto pictureEntry = reinterpret_cast<uint8_t* const*>(gameImageBase + kInterfacePictureVtableEntryAddress);
    return isReadable(pictureEntry, sizeof(*pictureEntry)) &&
           *pictureEntry == gameImageBase + kGetInterfacePictureAddress &&
           isCallTo(gameImageBase + kDrawPreviewCallAddress, gameImageBase + kDrawPreviewAddress);
}

bool installViewHooks(uint8_t* gameImageBase, const ViewCallbacks& viewCallbacks) {
    imageBase = gameImageBase;
    callbacks = viewCallbacks;
    originalGetInterfacePicture =
        reinterpret_cast<GetInterfacePictureFunction>(gameImageBase + kGetInterfacePictureAddress);
    originalDrawPreview = gameImageBase + kDrawPreviewAddress;
    void* pictureHook = reinterpret_cast<void*>(&getInterfacePictureWithCustomRace);
    return redirectCall(gameImageBase + kDrawPreviewCallAddress, &drawPreviewWithCustomRace) &&
           writeProtected(gameImageBase + kInterfacePictureVtableEntryAddress, &pictureHook, sizeof(pictureHook));
}
