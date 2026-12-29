#include "sound_hook.h"

#include "code_patch.h"
#include "local_player.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kPlaySampleAddress = 0x29A260;
constexpr uintptr_t kPlaySampleCallAddress = 0x10C453;
// The program's table entry for the function of the sound library that opens a music file.
constexpr uintptr_t kOpenStreamEntryAddress = 0xB15718;
constexpr uintptr_t kOpenStreamCallAddress = 0x29A0AA;
constexpr uint8_t kIndirectCallCode[] = {0xFF, 0x15};

struct SampleArguments {
    const uint8_t* data;
    int32_t alternativeCount;
    uint32_t size;
};

using OpenStreamFunction = void*(__stdcall*)(void* driver, const char* path, int32_t memorySize);

uint8_t* imageBase = nullptr;
SoundCallbacks callbacks{};
OpenStreamFunction originalOpenStream = nullptr;
const void* originalPlaySample = nullptr;

void __cdecl chooseSample(int soundNumber, SampleArguments* arguments) {
    SoundSample sample{arguments->data, arguments->size};
    callbacks.onSound(getLocalPlayer(imageBase), soundNumber, sample);
    arguments->data = sample.data;
    arguments->size = sample.size;
}

// Called in place of the function that plays a sample, with the number of the sound still in edi.
__declspec(naked) void playSampleWithCustomRace() {
    __asm {
        pushad
        lea eax, [esp + 36]
        push eax
        push edi
        call chooseSample
        add esp, 8
        popad
        jmp originalPlaySample
    }
}

void* __stdcall openStreamWithCustomRace(void* driver, const char* path, int32_t memorySize) {
    const std::string chosenPath = callbacks.onMusic(getLocalPlayer(imageBase), path);
    void* stream = originalOpenStream(driver, chosenPath.c_str(), memorySize);
    return stream != nullptr ? stream : originalOpenStream(driver, path, memorySize);
}

}  // namespace

bool isSoundCodeSupported(uint8_t* gameImageBase) {
    const uint8_t* openStreamCall = gameImageBase + kOpenStreamCallAddress;
    return isCallTo(gameImageBase + kPlaySampleCallAddress, gameImageBase + kPlaySampleAddress) &&
           hasBytes(openStreamCall, kIndirectCallCode, sizeof(kIndirectCallCode)) &&
           readField<uint8_t*>(openStreamCall, sizeof(kIndirectCallCode)) == gameImageBase + kOpenStreamEntryAddress;
}

bool installSoundHooks(uint8_t* gameImageBase, const SoundCallbacks& soundCallbacks) {
    imageBase = gameImageBase;
    callbacks = soundCallbacks;
    originalPlaySample = gameImageBase + kPlaySampleAddress;
    originalOpenStream = readField<OpenStreamFunction>(gameImageBase, kOpenStreamEntryAddress);
    const OpenStreamFunction openStreamHook = &openStreamWithCustomRace;
    return redirectCall(gameImageBase + kPlaySampleCallAddress, &playSampleWithCustomRace) &&
           writeProtected(gameImageBase + kOpenStreamEntryAddress, &openStreamHook, sizeof(openStreamHook));
}
