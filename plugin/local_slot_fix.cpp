#include "local_slot_fix.h"

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kFindLocalSlotAddress = 0x10A250;
constexpr uintptr_t kGameSettingsPointerAddress = 0xE968A0;
constexpr uintptr_t kGameLogicPointerAddress = 0x10540B8;
constexpr uintptr_t kNetworkPointerAddress = 0x1054100;

// "cmp dword ptr [game logic],0; je; mov edx,[settings]" without the addresses, which Windows may change.
constexpr uint8_t kCompareCode[] = {0x83, 0x3D};
constexpr size_t kCompareSize = 7;
constexpr uint8_t kAfterCompareCode[] = {0x74, 0x5C, 0x8B, 0x15};

constexpr size_t kConnectionOffset = 0xA30;
constexpr size_t kConnectionIdentityOffset = 0x20;
constexpr size_t kSlotCountOffset = 0x338;
constexpr size_t kIdentitiesOffset = 0xD8;
constexpr int kMaxSlotCount = 8;
constexpr int8_t kUnknownSlot = -1;
// The game gives this identity to the local player when there is no connection.
constexpr int32_t kIdentityWithoutConnection = 0;

const uint8_t* imageBase = nullptr;

const void* findConnection(const uint8_t* gameImageBase) {
    const void* network = readField<const void*>(gameImageBase, kNetworkPointerAddress);
    return network == nullptr ? nullptr : readField<const void*>(network, kConnectionOffset);
}

int32_t getLocalIdentity() {
    const void* connection = findConnection(imageBase);
    return connection == nullptr ? kIdentityWithoutConnection
                                 : readField<int32_t>(connection, kConnectionIdentityOffset);
}

// The game's own function skips the search without a connection; the rest is the same.
int8_t __cdecl findLocalSlot() {
    const auto* settings = readField<const uint8_t*>(imageBase, kGameSettingsPointerAddress);
    if (readField<const void*>(imageBase, kGameLogicPointerAddress) == nullptr || settings == nullptr) {
        return kUnknownSlot;
    }
    const int slotCount = readField<int32_t>(settings, kSlotCountOffset);
    if (slotCount > kMaxSlotCount) {
        return kUnknownSlot;
    }
    const int32_t identity = getLocalIdentity();
    for (int slot = 0; slot < slotCount; ++slot) {
        if (readField<int32_t>(settings, kIdentitiesOffset + sizeof(int32_t) * slot) == identity) {
            return static_cast<int8_t>(slot);
        }
    }
    return 0;
}

}  // namespace

bool isConnected(const uint8_t* gameImageBase) {
    return findConnection(gameImageBase) != nullptr;
}

bool isLocalSlotCodeSupported(const uint8_t* gameImageBase) {
    const uint8_t* code = gameImageBase + kFindLocalSlotAddress;
    return hasBytes(code, kCompareCode, sizeof(kCompareCode)) &&
           hasBytes(code + kCompareSize, kAfterCompareCode, sizeof(kAfterCompareCode));
}

bool installLocalSlotFix(uint8_t* gameImageBase) {
    imageBase = gameImageBase;
    return replaceWithJump(gameImageBase + kFindLocalSlotAddress, kCompareSize, &findLocalSlot);
}
