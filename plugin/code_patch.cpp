#include "code_patch.h"

#include <windows.h>

#include <cstring>
#include <vector>

namespace {

constexpr uint8_t kJumpOpcode = 0xE9;
constexpr uint8_t kCallOpcode = 0xE8;
constexpr uint8_t kNoOperation = 0x90;
constexpr size_t kBranchSize = 5;

int32_t getBranchDistance(const uint8_t* instruction, const void* target) {
    return static_cast<const uint8_t*>(target) - (instruction + kBranchSize);
}

}  // namespace

bool isReadable(const void* address, size_t size) {
    MEMORY_BASIC_INFORMATION region{};
    if (VirtualQuery(address, &region, sizeof(region)) == 0 || region.State != MEM_COMMIT ||
        (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    const auto regionEnd = static_cast<const uint8_t*>(region.BaseAddress) + region.RegionSize;
    return static_cast<const uint8_t*>(address) + size <= regionEnd;
}

bool hasBytes(const uint8_t* address, const uint8_t* expected, size_t size) {
    return isReadable(address, size) && std::memcmp(address, expected, size) == 0;
}

bool writeProtected(void* target, const void* content, size_t size) {
    DWORD originalProtection = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &originalProtection)) {
        return false;
    }
    std::memcpy(target, content, size);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    return VirtualProtect(target, size, originalProtection, &originalProtection) != FALSE;
}

bool replaceWithJump(uint8_t* code, size_t replacedSize, const void* handler) {
    std::vector<uint8_t> jump(replacedSize, kNoOperation);
    jump[0] = kJumpOpcode;
    writeField(jump.data(), 1, getBranchDistance(code, handler));
    return writeProtected(code, jump.data(), jump.size());
}

void* createTrampoline(const uint8_t* code, size_t copiedSize) {
    const size_t size = copiedSize + kBranchSize;
    auto* trampoline =
        static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline != nullptr) {
        std::memcpy(trampoline, code, copiedSize);
        trampoline[copiedSize] = kJumpOpcode;
        writeField(trampoline, copiedSize + 1, getBranchDistance(trampoline + copiedSize, code + copiedSize));
        FlushInstructionCache(GetCurrentProcess(), trampoline, size);
    }
    return trampoline;
}

bool isCallTo(const uint8_t* callInstruction, const uint8_t* expectedFunction) {
    return isReadable(callInstruction, kBranchSize) && *callInstruction == kCallOpcode &&
           readField<int32_t>(callInstruction, 1) == getBranchDistance(callInstruction, expectedFunction);
}

bool redirectCall(uint8_t* callInstruction, const void* handler) {
    const int32_t distance = getBranchDistance(callInstruction, handler);
    return writeProtected(callInstruction + 1, &distance, sizeof(distance));
}
