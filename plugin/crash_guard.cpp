#include "crash_guard.h"

#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
// Ubisoft's online service runs background jobs step by step and stops the whole game when a job has no next step.
constexpr uintptr_t kRunJobStepAddress = 0x468520;
constexpr uintptr_t kRunJobStepCallAddress = 0x454058;
constexpr uintptr_t kFailJobAddress = 0x483D50;
constexpr uint8_t kFailJobCode[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30};
constexpr uintptr_t kCreateServiceTextAddress = 0x312910;
constexpr uint8_t kCreateServiceTextCode[] = {0x55, 0x8B, 0xEC};
constexpr size_t kExtendedStepOffset = 0x08;
// The service's own number for a cancelled job.
constexpr int32_t kJobCancelledError = 0xFFFE;
constexpr int32_t kUnknownLine = -1;

// Changing a player in the start menu tells the other computers, but a game without network has no connection:
// "mov edx,[ecx]; push 0C21h", followed by the rest of the call.
constexpr uintptr_t kSendPlayerChangeAddress = 0x1A4D75;
constexpr uint8_t kSendPlayerChangeCode[] = {0x8B, 0x11, 0x68, 0x21, 0x0C, 0x00, 0x00};
constexpr uintptr_t kAfterSendPlayerChangeAddress = 0x1A4D87;
constexpr uint8_t kAfterSendPlayerChangeCode[] = {0x6A, 0x00, 0x68};

struct JobError {
    int32_t code;
    void* text;
    const char* characters;
    const char* sourceFile;
    int32_t line;
};

using RunJobStepFunction = void(__fastcall*)(void* steps, void*, void* job);
using FailJobFunction = void(__fastcall*)(void* job, void*, const JobError* error);
using CreateServiceTextFunction = void(__fastcall*)(void** text, void*, const char* characters);

RunJobStepFunction runJobStep = nullptr;
FailJobFunction failJob = nullptr;
CreateServiceTextFunction createServiceText = nullptr;
void* sendPlayerChangeReturnAddress = nullptr;
void* afterSendPlayerChangeAddress = nullptr;

void cancelJob(void* job) {
    static constexpr char kReason[] = "Job has no next step";
    JobError error{kJobCancelledError, nullptr, kReason, nullptr, kUnknownLine};
    // The service shares its texts by counting their users; this one is never released, which costs a few bytes.
    createServiceText(&error.text, nullptr, kReason);
    failJob(job, nullptr, &error);
}

void __fastcall runJobStepIfPresent(void* steps, void* unusedEdx, void* job) {
    const bool hasStep =
        readField<void*>(steps, 0) != nullptr || readField<void*>(steps, kExtendedStepOffset) != nullptr;
    if (hasStep) {
        runJobStep(steps, unusedEdx, job);
    } else {
        cancelJob(job);
    }
}

// Runs with the connection in ecx and four of the call's arguments on the stack.
__declspec(naked) void sendPlayerChangeIfConnected() {
    __asm {
        test ecx, ecx
        je noConnection
        mov edx, [ecx]
        push 0C21h
        jmp sendPlayerChangeReturnAddress
    noConnection:
        add esp, 16
        jmp afterSendPlayerChangeAddress
    }
}

}  // namespace

bool isCrashGuardSupported(const uint8_t* gameImageBase) {
    return isCallTo(gameImageBase + kRunJobStepCallAddress, gameImageBase + kRunJobStepAddress) &&
           hasBytes(gameImageBase + kFailJobAddress, kFailJobCode, sizeof(kFailJobCode)) &&
           hasBytes(gameImageBase + kCreateServiceTextAddress, kCreateServiceTextCode,
                    sizeof(kCreateServiceTextCode)) &&
           hasBytes(gameImageBase + kSendPlayerChangeAddress, kSendPlayerChangeCode, sizeof(kSendPlayerChangeCode)) &&
           hasBytes(gameImageBase + kAfterSendPlayerChangeAddress, kAfterSendPlayerChangeCode,
                    sizeof(kAfterSendPlayerChangeCode));
}

bool installCrashGuard(uint8_t* gameImageBase) {
    runJobStep = reinterpret_cast<RunJobStepFunction>(gameImageBase + kRunJobStepAddress);
    failJob = reinterpret_cast<FailJobFunction>(gameImageBase + kFailJobAddress);
    createServiceText = reinterpret_cast<CreateServiceTextFunction>(gameImageBase + kCreateServiceTextAddress);
    uint8_t* sendPlayerChange = gameImageBase + kSendPlayerChangeAddress;
    sendPlayerChangeReturnAddress = sendPlayerChange + sizeof(kSendPlayerChangeCode);
    afterSendPlayerChangeAddress = gameImageBase + kAfterSendPlayerChangeAddress;
    return redirectCall(gameImageBase + kRunJobStepCallAddress, &runJobStepIfPresent) &&
           replaceWithJump(sendPlayerChange, sizeof(kSendPlayerChangeCode), &sendPlayerChangeIfConnected);
}
