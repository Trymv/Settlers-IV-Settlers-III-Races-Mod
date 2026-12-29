#pragma once
#include <cstddef>
#include <cstdint>

// Reading, checking and changing the running game's code.
bool isReadable(const void* address, size_t size);
bool hasBytes(const uint8_t* address, const uint8_t* expected, size_t size);
bool writeProtected(void* target, const void* content, size_t size);

// Replaces whole instructions by a jump; the handler has to do their work and continue after them.
bool replaceWithJump(uint8_t* code, size_t replacedSize, const void* handler);

// Runs a copy of whole instructions without relative addresses, and continues after the original ones.
void* createTrampoline(const uint8_t* code, size_t copiedSize);

// The code must hold a relative call to the expected function.
bool isCallTo(const uint8_t* callInstruction, const uint8_t* expectedFunction);
bool redirectCall(uint8_t* callInstruction, const void* handler);

template <typename Value>
Value readField(const void* object, size_t offset) {
    Value value{};
    const auto source = static_cast<const uint8_t*>(object) + offset;
    for (size_t i = 0; i < sizeof(Value); ++i) {
        reinterpret_cast<uint8_t*>(&value)[i] = source[i];
    }
    return value;
}

template <typename Value>
void writeField(void* object, size_t offset, Value value) {
    const auto target = static_cast<uint8_t*>(object) + offset;
    for (size_t i = 0; i < sizeof(Value); ++i) {
        target[i] = reinterpret_cast<const uint8_t*>(&value)[i];
    }
}
