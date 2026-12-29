// Runs the game's real picture code, mapped from S4_Main.exe, with and without the custom race hook.
// Usage: hook_test <S4_Main.exe> <Gfx directory> <CustomRaces directory>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../plugin/building_images.h"
#include "../plugin/code_patch.h"
#include "../plugin/combat_hook.h"
#include "../plugin/custom_races.h"
#include "../plugin/goods_hook.h"
#include "../plugin/race_choice.h"
#include "../plugin/race_menu_hook.h"

namespace {

constexpr uintptr_t kGfxManagerPointerAddress = 0xE94814;
constexpr uintptr_t kGetBuildingGfxInfoAddress = 0x621C0;
constexpr uintptr_t kDecodeImageAddress = 0x26F0E0;
constexpr uintptr_t kDecodeInterfacePictureAddress = 0x277D80;
constexpr uintptr_t kLocalPlayerAddress = 0xE9482C;
constexpr uintptr_t kRunJobStepAddress = 0x468520;
constexpr uintptr_t kRunJobStepCallAddress = 0x454058;
constexpr uintptr_t kFailJobAddress = 0x483D50;
constexpr uintptr_t kCreateServiceTextAddress = 0x312910;
constexpr uintptr_t kSendPlayerChangeAddress = 0x1A4D75;
constexpr uintptr_t kAfterSendPlayerChangeAddress = 0x1A4D87;
constexpr uintptr_t kObjectTableAddress = 0xE9BC38;
constexpr uintptr_t kInterfacePictureVtableEntryAddress = 0xC2D280;
constexpr int kRomanInterfaceFile = 9;
constexpr int kMenuInterfaceFile = 0;
constexpr int kRomanSymbolPicture = 33;
constexpr uintptr_t kGameSettingsPointerAddress = 0xE968A0;
constexpr uintptr_t kGameHostPointerAddress = 0xEDCCF0;
constexpr uintptr_t kChangeSettingReferenceAddress = 0x19DF45;
constexpr uintptr_t kArmyPageSymbolAddress = 0x91492;
constexpr uintptr_t kEconomyPageSymbolAddress = 0x928E4;
constexpr uintptr_t kPushFromTableSize = 7;
constexpr uintptr_t kCopyRaceToScreenStart = 0x11CC57;
constexpr uintptr_t kCopyRaceToScreenEnd = 0x11CC66;
constexpr uintptr_t kSymbolTableReferenceAddress = 0x8AED3;
constexpr uintptr_t kDestroySettingsCallAddress = 0x10E633;
constexpr uintptr_t kDestroySettingsAddress = 0x106600;
constexpr uintptr_t kAddPlayerCallAddress = 0xFE5AD;
constexpr uintptr_t kAddPlayerAddress = 0x109F80;
constexpr uintptr_t kAddedPlayerCountAddress = 0xE94828;
constexpr uintptr_t kLoadGameCallAddress = 0xFDB6C;
constexpr uintptr_t kLoadGameAddress = 0xFE910;
constexpr uintptr_t kSaveGameCallAddress = 0x119394;
constexpr uintptr_t kSaveGameAddress = 0xFEEF0;
constexpr int kStepForward = 5;
constexpr int kStepBackward = 6;
constexpr int kBakeryMenuPicture = 755;
constexpr int kUncoveredPanelPicture = 904;
constexpr uintptr_t kPreviewCallAddress = 0xEE1A4;
constexpr uintptr_t kDrawPreviewAddress = 0x25ACF0;
constexpr uintptr_t kFindClickedObjectAddress = 0xED630;
constexpr uintptr_t kFindClickedObjectCallAddresses[] = {0xEB3FA, 0xEB61D};
constexpr uintptr_t kGetScreenPositionAddress = 0x25A2E0;
constexpr uintptr_t kZoomAddress = 0xD69274;
constexpr uintptr_t kMapSizeAddress = 0x1054138;
constexpr uintptr_t kObjectMapAddress = 0x11630DC;
constexpr int kTestMapSize = 64;
constexpr uintptr_t kTowerRoleVtableAddress = 0xC58F8C;
constexpr int kTestTile = 30;
constexpr uint16_t kBackBuildingNumber = 11;
constexpr uint16_t kFrontBuildingNumber = 12;
constexpr uint16_t kSoldierNumber = 13;
constexpr uintptr_t kSmokeCallAddress = 0x186DCD;
constexpr uintptr_t kStartEffectAddress = 0x140DA0;
constexpr uintptr_t kStartStepAddress = 0x186D75;
constexpr uintptr_t kAfterStartStepAddress = 0x186DA5;
constexpr uintptr_t kHouseWorkerVtableAddress = 0xC5B8B0;
constexpr int kBuildingObjectNumber = 7;
constexpr int kBakeryJob = 10;
constexpr uint32_t kVisibleFlag = 0x100;
constexpr int kButcherPutStep = 6;
constexpr uintptr_t kBuildingVtableAddress = 0xC585E4;
constexpr int kGetGfxInfosVtableIndex = 5;
constexpr size_t kGraphicsFileHeaderSize = 0x14;
constexpr int kRomanBuildingFile = 10;
constexpr int kUncoveredBuildingJob = 26;
constexpr int kSmallTowerJob = 46;
constexpr int kBigTowerJob = 47;
constexpr int kCastleJob = 48;
constexpr int kMillJob = 9;
constexpr uintptr_t kStoreDoorAddress = 0x135C95;
constexpr uintptr_t kAfterStoreDoorAddress = 0x135CA0;
constexpr uint8_t kReturnOpcode = 0xC3;
constexpr int kBuildingPosition = (200 << 16) + 300;
constexpr int kRomanMillDoorPosition = (202 << 16) + 302;
constexpr int kEgyptianMillDoorPosition = (204 << 16) + 298;
constexpr int kOtherDoorBits = 0x05;
constexpr int kMillWheelDirection = 2;
constexpr int kMillWheelFrameCount = 5;
constexpr int kMillWheelLayer = 5;
constexpr int kAnimalRanchJob = 12;
constexpr int kFirstAnimalDirection = 2;
constexpr int kLastAnimalFrame = 30;
constexpr int kAnimalCount = 6;
constexpr int kFinishedDirection = 1;
constexpr int kCastleBaseDirection = 3;
constexpr int kProductionBuildingJobs[] = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                           19, 20, 21, 22, 23, 24, 27, 28, 33, 34, 35, 40, 41, 42, 43, 44, 45,
                                           52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69,
                                           70, 71, 72, 73, 74, 75, 76, 77, 78, 79};
constexpr uintptr_t kPlaySampleAddress = 0x29A260;
constexpr uintptr_t kPlaySampleCallAddress = 0x10C453;
constexpr uintptr_t kOpenStreamEntryAddress = 0xB15718;
constexpr int kAxeSound = 12;
constexpr int kRainSound = 47;
constexpr uint32_t kOriginalSampleSize = 4;
constexpr size_t kFirstCarrierFrame = 6;
constexpr uint32_t kFirstCarrierImageNumber = 1000006;
constexpr uint32_t kFirstCustomSettlerNumber = 2000000;
constexpr int kFirstCastleTowerDirection = 4;
constexpr int kFirstCastleTowerWallLayer = 6;
constexpr int kCastleTowerCount = 3;
constexpr int kFinishedFlags = 1;
constexpr int kFinishedAndFrontWallFlags = 9;
constexpr int kConstructionFlags = 3;
constexpr uint16_t kFirstCustomImageNumber = 20000;
constexpr size_t kImageHeaderSize = 12;
constexpr int kGuardRowCount = 400;
constexpr uint16_t kUntouchedPixel = 0xABCD;
constexpr PicturePosition kRomanFlagPosition{-12, -96};
constexpr PicturePosition kRomanFirstArcherPosition{-20, -51};
constexpr PicturePosition kEgyptianFlagPosition{-33, -123};
constexpr PicturePosition kEgyptianFirstArcherPosition{-41, -53};
constexpr PicturePosition kRomanCastleFirstArcherPosition{-41, -19};
constexpr PicturePosition kEgyptianCastleFirstArcherPosition{60, -121};
constexpr PicturePosition kWalkingSoldierPosition{5, 5};

int failureCount = 0;
uint8_t* gameImage = nullptr;
int requestedImageFlags = 0;
uint8_t temporaryReturn = kReturnOpcode;
const uint8_t* romanBuildingJobs = nullptr;

void check(bool isPassed, const char* description) {
    std::printf("%s  %s\n", isPassed ? "PASS" : "FAIL", description);
    failureCount += isPassed ? 0 : 1;
}

std::vector<uint8_t> readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void applyRelocations(uint8_t* image, const IMAGE_NT_HEADERS32& headers) {
    const uint32_t delta = reinterpret_cast<uintptr_t>(image) - headers.OptionalHeader.ImageBase;
    const auto& directory = headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    uint32_t position = directory.VirtualAddress;
    while (position < directory.VirtualAddress + directory.Size) {
        const auto block = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(image + position);
        const auto entries = reinterpret_cast<const uint16_t*>(block + 1);
        const size_t entryCount = (block->SizeOfBlock - sizeof(*block)) / sizeof(uint16_t);
        for (size_t i = 0; i < entryCount; ++i) {
            if (entries[i] >> 12 == IMAGE_REL_BASED_HIGHLOW) {
                *reinterpret_cast<uint32_t*>(image + block->VirtualAddress + (entries[i] & 0xFFF)) += delta;
            }
        }
        position += block->SizeOfBlock;
    }
}

uint8_t* mapGameImage(const std::string& path) {
    const auto file = readFile(path);
    const auto dosHeader = reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
    const auto headers = reinterpret_cast<const IMAGE_NT_HEADERS32*>(file.data() + dosHeader->e_lfanew);
    auto image = static_cast<uint8_t*>(VirtualAlloc(nullptr, headers->OptionalHeader.SizeOfImage,
                                                    MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    const auto sections = IMAGE_FIRST_SECTION(headers);
    for (int i = 0; i < headers->FileHeader.NumberOfSections; ++i) {
        std::memcpy(image + sections[i].VirtualAddress, file.data() + sections[i].PointerToRawData,
                    sections[i].SizeOfRawData);
    }
    applyRelocations(image, *headers);
    return image;
}

// Turns file offsets into pointers, as the game does after loading a graphics index.
void resolveOffsets(std::vector<uint8_t>& index, const std::vector<uint8_t>& target) {
    for (size_t position = kGraphicsFileHeaderSize; position + 4 <= index.size(); position += 4) {
        auto entry = reinterpret_cast<uint32_t*>(index.data() + position);
        *entry = *entry == 0 ? 0 : reinterpret_cast<uintptr_t>(target.data()) + *entry;
    }
}

struct GraphicsFiles {
    std::vector<uint8_t> images, frames, directions, jobs, palettes, paletteIndex;

    explicit GraphicsFiles(const std::string& basePath)
        : images(readFile(basePath + ".gfx")), frames(readFile(basePath + ".gil")),
          directions(readFile(basePath + ".dil")), jobs(readFile(basePath + ".jil")),
          palettes(readFile(basePath + ".p46")), paletteIndex(readFile(basePath + ".pi4")) {
        resolveOffsets(frames, images);
        resolveOffsets(directions, frames);
        resolveOffsets(jobs, directions);
        resolveOffsets(paletteIndex, palettes);
    }
};

std::vector<uint8_t> createGfxManager(GraphicsFiles& files) {
    std::vector<uint8_t> manager(0x1000);
    const auto setField = [&manager](size_t offset, uint32_t value) {
        std::memcpy(manager.data() + offset, &value, sizeof(value));
    };
    setField(0x5EC + kRomanBuildingFile * 8, reinterpret_cast<uintptr_t>(files.jobs.data()));
    setField(0x5F0 + kRomanBuildingFile * 8, (files.jobs.size() - kGraphicsFileHeaderSize) / 4);
    setField(0x2A4 + kRomanBuildingFile * 4, reinterpret_cast<uintptr_t>(files.paletteIndex.data()));
    return manager;
}

struct FakeBuilding {
    alignas(4) uint8_t bytes[0x100] = {};

    FakeBuilding(int playerNumber, uint16_t job, void* role) {
        const auto vtable = gameImage + kBuildingVtableAddress;
        std::memcpy(bytes, &vtable, sizeof(vtable));
        std::memcpy(bytes + 0x0C, &job, sizeof(job));
        bytes[0x20] = static_cast<uint8_t>(playerNumber << 4);
        std::memcpy(bytes + 0x50, &role, sizeof(role));
    }
};

using GetBuildingGfxInfo = void(__fastcall*)(void* manager, void*, GameObjectPicture*, uint32_t race,
                                             uint32_t job, uint32_t flags, void* effects);

const uint8_t* getRomanImage(int job, int direction, int frame = 0) {
    const auto jobs = reinterpret_cast<const uint8_t* const* const* const*>(romanBuildingJobs + kGraphicsFileHeaderSize);
    return jobs[job][direction][frame];
}

// The castle draws its towers and their walls as separate layers, with tower and wall images alternating.
void addCastleTowers(GameObjectPicture& picture) {
    for (int i = 0; i < kCastleTowerCount; ++i) {
        picture.layers[i] = getRomanImage(kCastleJob, kFirstCastleTowerDirection + 2 * i);
        picture.layers[kFirstCastleTowerWallLayer + i] =
            getRomanImage(kCastleJob, kFirstCastleTowerDirection + 2 * i + 1);
    }
}

void __fastcall fillPictureThroughGame(void*, void*, const FakeBuilding* building, GameObjectPicture* picture) {
    uint16_t job = 0;
    std::memcpy(&job, building->bytes + 0x0C, sizeof(job));
    std::memset(static_cast<void*>(picture), 0, sizeof(*picture));
    void* manager = *reinterpret_cast<void**>(gameImage + kGfxManagerPointerAddress);
    reinterpret_cast<GetBuildingGfxInfo>(gameImage + kGetBuildingGfxInfoAddress)(
        manager, nullptr, picture, building->bytes[0x20] & 0x0F, job, requestedImageFlags, nullptr);
    if (job == kCastleJob) {
        addCastleTowers(*picture);
    }
    picture->flagPosition = kRomanFlagPosition;
    picture->settlers[0] = {picture->mainImage, picture->palette, kRomanFirstArcherPosition};
    picture->settlers[1] = {picture->mainImage, picture->palette, kWalkingSoldierPosition};
}

// The castle's own drawing code swaps the main image of a finished castle for the castle without towers.
GameObjectPicture createFinishedCastlePicture() {
    GameObjectPicture picture{};
    picture.mainImage = getRomanImage(kCastleJob, kCastleBaseDirection);
    addCastleTowers(picture);
    picture.settlers[0] = {picture.mainImage, nullptr, kRomanCastleFirstArcherPosition};
    return picture;
}

struct FakeRole {
    void** vtable;
};

GameObjectPicture getPicture(int playerNumber, uint16_t job, int imageFlags, uint16_t objectNumber = 0) {
    void* roleVtable[6] = {};
    roleVtable[5] = reinterpret_cast<void*>(&fillPictureThroughGame);
    FakeRole role{roleVtable};
    FakeBuilding building(playerNumber, job, &role);
    std::memcpy(building.bytes + 0x08, &objectNumber, sizeof(objectNumber));
    requestedImageFlags = imageFlags;
    using GetGfxInfos = GameObjectPicture*(__fastcall*)(void*, void*);
    void** vtable = *reinterpret_cast<void***>(building.bytes);
    return *reinterpret_cast<GetGfxInfos>(vtable[kGetGfxInfosVtableIndex])(&building, nullptr);
}

uint16_t getImageNumber(const uint8_t* image) {
    uint16_t number = 0;
    if (image != nullptr) {
        std::memcpy(&number, image + 10, sizeof(number));
    }
    return number;
}

bool isSamePicture(const GameObjectPicture& first, const GameObjectPicture& second) {
    return first.mainImage == second.mainImage && first.palette == second.palette &&
           first.constructionImage == second.constructionImage &&
           std::memcmp(first.layers, second.layers, sizeof(first.layers)) == 0;
}

// The game's decoder takes two arguments in registers but leaves the stack to its caller,
// which matches no C++ calling convention.
void decodeWithGameCode(uintptr_t decoderAddress, const uint16_t* palette, const uint8_t* pixelData, uint16_t* target,
                        int bytesPerRow, int width) {
    const void* decoder = gameImage + decoderAddress;
    __asm {
        push width
        push bytesPerRow
        push target
        mov ecx, palette
        mov edx, pixelData
        call decoder
        add esp, 12
    }
}

struct DecodedImage {
    std::vector<uint16_t> pixels;
    size_t imagePixelCount;

    bool isGuardUntouched() const {
        return std::all_of(pixels.begin() + imagePixelCount, pixels.end(), isUntouched);
    }
    size_t countDrawnPixels() const {
        const size_t untouchedCount = std::count_if(pixels.begin(), pixels.begin() + imagePixelCount, isUntouched);
        return imagePixelCount - untouchedCount;
    }
    static bool isUntouched(uint16_t pixel) { return pixel == kUntouchedPixel; }
};

DecodedImage decodeWithGuardRows(uintptr_t decoderAddress, const uint8_t* image, const uint16_t* palette) {
    uint16_t size[2];
    std::memcpy(size, image, sizeof(size));
    const size_t imagePixelCount = static_cast<size_t>(size[0]) * size[1];
    DecodedImage decoded{std::vector<uint16_t>(imagePixelCount + static_cast<size_t>(size[0]) * kGuardRowCount,
                                               kUntouchedPixel), imagePixelCount};
    decodeWithGameCode(decoderAddress, palette, image + kImageHeaderSize, decoded.pixels.data(), size[0] * 2, size[0]);
    return decoded;
}

// Returns whether the game's own decoder fills exactly the image's rows and nothing below them.
bool isDecodedWithinItsRows(const uint8_t* image, const uint16_t* palette) {
    const auto decoded = decodeWithGuardRows(kDecodeImageAddress, image, palette);
    return decoded.countDrawnPixels() == decoded.imagePixelCount && decoded.isGuardUntouched();
}

// The decoder of the menus skips transparent pixels instead of clearing them.
bool isInterfacePictureValid(const uint8_t* image, const uint16_t* palette) {
    const auto decoded = decodeWithGuardRows(kDecodeInterfacePictureAddress, image, palette);
    return decoded.countDrawnPixels() > 0 && decoded.countDrawnPixels() < decoded.imagePixelCount &&
           decoded.isGuardUntouched();
}

void testImageEndings(uint16_t job) {
    const auto finished = getPicture(2, job, kFinishedAndFrontWallFlags);
    const auto construction = getPicture(2, job, kConstructionFlags);
    check(isDecodedWithinItsRows(finished.mainImage, finished.palette), "game decoder stops after finished image");
    check(isDecodedWithinItsRows(finished.layers[5], finished.palette), "game decoder stops after front wall");
    check(isDecodedWithinItsRows(construction.constructionImage, finished.palette),
          "game decoder stops after construction site");
}

void testCastleTowersAreHidden() {
    const auto roman = getPicture(1, kCastleJob, kFinishedAndFrontWallFlags);
    const auto custom = getPicture(2, kCastleJob, kFinishedAndFrontWallFlags);
    bool areRomanTowersKept = true;
    bool areCustomTowersHidden = true;
    for (int i = 0; i < kCastleTowerCount; ++i) {
        areRomanTowersKept = areRomanTowersKept && roman.layers[i] != nullptr &&
                             roman.layers[kFirstCastleTowerWallLayer + i] != nullptr;
        areCustomTowersHidden = areCustomTowersHidden && custom.layers[i] == nullptr &&
                                custom.layers[kFirstCastleTowerWallLayer + i] == nullptr;
    }
    check(areRomanTowersKept, "player 1 castle keeps its Roman towers");
    check(areCustomTowersHidden, "player 2 castle has no Roman tower pieces");
}

struct DoorCodeResult {
    int doorPosition;
    int nextFieldX;
    int nextFieldY;
};

// Runs the part of the game's building constructor that stores the door, up to a temporary return after it.
DoorCodeResult storeDoorThroughGame(int playerNumber, int job) {
    FakeBuilding building(playerNumber, 0, nullptr);
    std::memcpy(building.bytes + 0x18, &kBuildingPosition, sizeof(kBuildingPosition));
    uint8_t record[0x32C] = {};
    record[0x26] = kOtherDoorBits;
    record[0x27] = kOtherDoorBits + 1;
    const void* code = gameImage + kStoreDoorAddress;
    uint8_t* buildingBytes = building.bytes;
    uint8_t* recordBytes = record;
    int nextFieldX = 0;
    int nextFieldY = 0;
    std::swap(gameImage[kAfterStoreDoorAddress], temporaryReturn);
    __asm {
        push ebx
        push esi
        push edi
        mov edi, buildingBytes
        mov ebx, job
        mov edx, recordBytes
        mov eax, kRomanMillDoorPosition
        call code
        mov nextFieldX, eax
        mov nextFieldY, ecx
        pop edi
        pop esi
        pop ebx
    }
    std::swap(gameImage[kAfterStoreDoorAddress], temporaryReturn);
    int doorPosition = 0;
    std::memcpy(&doorPosition, building.bytes + 0x44, sizeof(doorPosition));
    return {doorPosition, nextFieldX, nextFieldY};
}

template <typename Value>
Value readAt(const void* object, size_t offset) {
    Value value{};
    std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
    return value;
}

template <typename Value>
void writeAt(void* object, size_t offset, Value value) {
    std::memcpy(static_cast<uint8_t*>(object) + offset, &value, sizeof(value));
}

int getDoorAfterDrawing(int playerNumber, uint16_t job) {
    void* roleVtable[6] = {};
    roleVtable[5] = reinterpret_cast<void*>(&fillPictureThroughGame);
    FakeRole role{roleVtable};
    FakeBuilding building(playerNumber, job, &role);
    std::memcpy(building.bytes + 0x18, &kBuildingPosition, sizeof(int));
    std::memcpy(building.bytes + 0x44, &kRomanMillDoorPosition, sizeof(int));
    requestedImageFlags = kFinishedFlags;
    using GetGfxInfos = GameObjectPicture*(__fastcall*)(void*, void*);
    reinterpret_cast<GetGfxInfos>((*reinterpret_cast<void***>(building.bytes))[kGetGfxInfosVtableIndex])(&building, nullptr);
    int door = 0;
    std::memcpy(&door, building.bytes + 0x44, sizeof(door));
    return door;
}

constexpr int32_t kRomanDoorTile = (12 << 16) + 12;
constexpr uint16_t kWorkerNumber = 21;
constexpr uint16_t kCarrierNumber = 22;

// Draws a mill of an old saved game, whose worker still stands at the Roman door.
struct OldMill {
    std::vector<uint16_t> objectMap = std::vector<uint16_t>(kTestMapSize * kTestMapSize);
    void* roleVtable[6] = {};
    uint8_t buildingRole[0x40] = {};
    uint8_t workerRole[0x40] = {};
    FakeBuilding building;
    FakeBuilding worker;

    explicit OldMill(int playerNumber) : building(playerNumber, kMillJob, buildingRole), worker(playerNumber, 0, nullptr) {
        roleVtable[5] = reinterpret_cast<void*>(&fillPictureThroughGame);
        writeAt(gameImage, kMapSizeAddress, kTestMapSize);
        writeAt(gameImage, kObjectMapAddress, objectMap.data());
        writeAt(gameImage, kObjectTableAddress + kWorkerNumber * 4, worker.bytes);
        writeAt(buildingRole, 0, &roleVtable[0]);
        writeAt(buildingRole, 8, kWorkerNumber);
        writeAt(building.bytes, 0x08, kFrontBuildingNumber);
        writeAt(building.bytes, 0x18, (10 << 16) + 10);
        writeAt(building.bytes, 0x44, kRomanDoorTile);
        writeAt(worker.bytes, 0x18, kRomanDoorTile);
        writeAt(worker.bytes, 0x58, &workerRole[0]);
        worker.bytes[0x0A] = 1;
        writeAt(workerRole, 0, gameImage + kHouseWorkerVtableAddress);
        writeAt(workerRole, 0x18, kRomanDoorTile);
        writeAt(workerRole, 0x20, kFrontBuildingNumber);
        getObject(kRomanDoorTile) = kWorkerNumber;
    }

    uint16_t& getObject(int32_t tile) { return objectMap[(tile >> 16) * kTestMapSize + (tile & 0xFFFF)]; }

    int32_t draw() {
        requestedImageFlags = kFinishedFlags;
        using GetGfxInfos = GameObjectPicture*(__fastcall*)(void*, void*);
        reinterpret_cast<GetGfxInfos>((*reinterpret_cast<void***>(building.bytes))[kGetGfxInfosVtableIndex])(&building,
                                                                                                             nullptr);
        return readAt<int32_t>(building.bytes, 0x44);
    }
};

void testWorkersOfOldBuildings() {
    OldMill mill(2);
    const int32_t door = kRomanDoorTile + kEgyptianMillDoorPosition - kRomanMillDoorPosition;
    mill.getObject(door) = kCarrierNumber;
    check(mill.draw() == door && mill.getObject(door) == kCarrierNumber && mill.getObject(kRomanDoorTile) == kWorkerNumber,
          "worker waits while a carrier stands on the new door tile");
    mill.getObject(door) = 0;
    mill.draw();
    check(mill.getObject(door) == kWorkerNumber && mill.getObject(kRomanDoorTile) == 0 &&
              readAt<int32_t>(mill.worker.bytes, 0x18) == door && readAt<int32_t>(mill.workerRole, 0x18) == door,
          "worker from an old save follows the door");
    OldMill walking(2);
    writeAt(walking.worker.bytes, 0x18, kRomanDoorTile + 5);
    walking.draw();
    check(readAt<int32_t>(walking.worker.bytes, 0x18) == kRomanDoorTile + 5, "worker who is on his way is left alone");
    OldMill roman(1);
    roman.draw();
    check(roman.getObject(kRomanDoorTile) == kWorkerNumber, "player 1 worker stays");
}

constexpr uint16_t kClosedDoorNumber = 23;
constexpr int32_t kTowerTile = (20 << 16) + 20;
constexpr int32_t kRomanSmallTowerDoor = kTowerTile + (2 << 16);
constexpr int32_t kEgyptianSmallTowerDoor = kTowerTile + (3 << 16) + 3;
constexpr uint32_t kClosedDoorFlags = 0x0201000D;

// A finished small tower with the closed door that the game itself puts on the map.
struct TowerWithDoor {
    std::vector<uint16_t> objectMap = std::vector<uint16_t>(kTestMapSize * kTestMapSize);
    void* roleVtable[6] = {};
    uint8_t record[0x32C] = {};
    uint8_t role[0x200] = {};
    FakeBuilding building;
    FakeBuilding closedDoor;
    void* originalPictureFunction = nullptr;

    TowerWithDoor(int playerNumber, int32_t doorPosition)
        : building(playerNumber, kSmallTowerJob, role), closedDoor(playerNumber, 0x45, nullptr) {
        writeAt(gameImage, kMapSizeAddress, kTestMapSize);
        writeAt(gameImage, kObjectMapAddress, objectMap.data());
        writeAt(gameImage, kObjectTableAddress + kClosedDoorNumber * 4, closedDoor.bytes);
        writeAt(gameImage, 0x11B45B8 + kClosedDoorNumber * 4, int32_t{-1});
        record[0x29] = 2;
        writeAt(role, 0, gameImage + kTowerRoleVtableAddress);
        writeAt(role, 0x178, &record[0]);
        writeAt(role, 0x182, kClosedDoorNumber);
        writeAt(building.bytes, 0x18, kTowerTile);
        writeAt(building.bytes, 0x44, doorPosition);
        writeAt(closedDoor.bytes, 0x08, kClosedDoorNumber);
        closedDoor.bytes[0x0A] = 1;
        writeAt(closedDoor.bytes, 0x14, kClosedDoorFlags);
        writeAt(closedDoor.bytes, 0x18, doorPosition);
        writeAt(closedDoor.bytes, 0x1C, 0xFFFF);
        getObject(doorPosition) = kClosedDoorNumber;
        reinterpret_cast<void(__fastcall*)(void*, int32_t)>(gameImage + 0x1BB330)(closedDoor.bytes, doorPosition);
        replacePictureFunction(&fillPictureThroughGame);
    }

    ~TowerWithDoor() {
        const auto position = readAt<int32_t>(closedDoor.bytes, 0x18);
        reinterpret_cast<void(__fastcall*)(void*, int32_t)>(gameImage + 0x1BB440)(closedDoor.bytes, position);
        writeAt(gameImage, kObjectTableAddress + kClosedDoorNumber * 4, static_cast<void*>(nullptr));
        replacePictureFunction(originalPictureFunction);
    }

    void replacePictureFunction(void* function) {
        auto entry = reinterpret_cast<void**>(gameImage + kTowerRoleVtableAddress) + 5;
        originalPictureFunction = *entry;
        DWORD protection = 0;
        VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &protection);
        *entry = function;
        VirtualProtect(entry, sizeof(*entry), protection, &protection);
    }

    uint16_t& getObject(int32_t tile) { return objectMap[(tile >> 16) * kTestMapSize + (tile & 0xFFFF)]; }

    void draw() {
        requestedImageFlags = kFinishedFlags;
        using GetGfxInfos = GameObjectPicture*(__fastcall*)(void*, void*);
        reinterpret_cast<GetGfxInfos>((*reinterpret_cast<void***>(building.bytes))[kGetGfxInfosVtableIndex])(&building,
                                                                                                             nullptr);
    }

    bool isClosedAt(int32_t tile) {
        return readAt<int32_t>(building.bytes, 0x44) == tile && readAt<int32_t>(closedDoor.bytes, 0x18) == tile &&
               getObject(tile) == kClosedDoorNumber && countDoorsOnMap() == 1 &&
               readAt<int32_t>(gameImage, 0x11B45B8 + kClosedDoorNumber * 4) == tile;
    }

    size_t countDoorsOnMap() const { return std::count(objectMap.begin(), objectMap.end(), kClosedDoorNumber); }
};

void testTowerDoors() {
    const int32_t smallTowerDoor = storeDoorThroughGame(2, kSmallTowerJob).doorPosition;
    check(smallTowerDoor == kBuildingPosition + (3 << 16) + 3, "new player 2 small tower gets the Egyptian door");
    check(storeDoorThroughGame(1, kSmallTowerJob).doorPosition == kRomanMillDoorPosition, "player 1 small tower keeps its door");
    {
        TowerWithDoor tower(2, kRomanSmallTowerDoor);
        tower.getObject(kEgyptianSmallTowerDoor) = kCarrierNumber;
        tower.draw();
        check(tower.getObject(kRomanSmallTowerDoor) == kClosedDoorNumber && tower.getObject(kEgyptianSmallTowerDoor) == kCarrierNumber,
              "closed door waits while someone stands on its new tile");
        tower.getObject(kEgyptianSmallTowerDoor) = 0;
        tower.draw();
        check(tower.isClosedAt(kEgyptianSmallTowerDoor), "closed door of an old tower moves to the Egyptian door");
        tower.draw();
        check(tower.isClosedAt(kEgyptianSmallTowerDoor), "closed door stays there");
    }
    {
        TowerWithDoor conquered(1, kEgyptianSmallTowerDoor);
        conquered.draw();
        check(conquered.isClosedAt(kRomanSmallTowerDoor), "tower conquered by a Roman gets the Roman door back");
    }
    {
        TowerWithDoor broken(2, kRomanSmallTowerDoor);
        writeAt(broken.role, 0x182, uint16_t{0});
        broken.draw();
        check(readAt<int32_t>(broken.building.bytes, 0x44) == kEgyptianSmallTowerDoor &&
                  broken.getObject(kRomanSmallTowerDoor) == kClosedDoorNumber,
              "tower with a broken door gets the Egyptian place without moving others");
    }
}

void testDoors() {
    const auto egyptian = storeDoorThroughGame(2, kMillJob);
    check(egyptian.doorPosition == kEgyptianMillDoorPosition, "player 2 mill gets the Egyptian door");
    check(egyptian.nextFieldX == kOtherDoorBits && egyptian.nextFieldY == kOtherDoorBits + 1,
          "constructor continues with the right values");
    check(storeDoorThroughGame(1, kMillJob).doorPosition == kRomanMillDoorPosition, "player 1 mill keeps its door");
    check(storeDoorThroughGame(2, kBigTowerJob).doorPosition == kBuildingPosition + (2 << 16) - 1,
          "new player 2 big tower gets the Egyptian door");
    check(storeDoorThroughGame(2, kCastleJob).doorPosition == kRomanMillDoorPosition, "player 2 castle keeps the original door");
    check(getDoorAfterDrawing(2, kMillJob) == kEgyptianMillDoorPosition, "player 2 mill from an old save gets its door");
    check(getDoorAfterDrawing(1, kMillJob) == kRomanMillDoorPosition, "player 1 mill from an old save keeps its door");
    check(getDoorAfterDrawing(1, kBigTowerJob) == kRomanMillDoorPosition, "player 1 tower from an old save keeps its door");
}

RacePack loadRacePack(const std::string& directory) {
    RacePack pack;
    const std::string path = directory + "\\egyptian.s4race";
    check(pack.load(std::wstring(path.begin(), path.end())), "race pack loads");
    return pack;
}

void testFinishedCastle(const RacePack& pack) {
    auto picture = createFinishedCastlePicture();
    check(replaceBuildingImages(picture, pack), "finished castle is replaced");
    const auto standard = pack.findReplacement(getImageNumber(getRomanImage(kCastleJob, kFinishedDirection)));
    check(getImageNumber(picture.mainImage) == getImageNumber(standard->data.data()),
          "finished castle looks like the castle at the end of its construction");
    check(picture.layers[0] == nullptr && picture.layers[kFirstCastleTowerWallLayer] == nullptr,
          "finished castle has no Roman towers");
    check(picture.settlers[0].position == kEgyptianCastleFirstArcherPosition, "finished castle's archer is moved");
}

void testAnimations(const RacePack& pack) {
    bool isEveryWheelFrameCustom = true;
    for (int i = 0; i < kMillWheelFrameCount; ++i) {
        GameObjectPicture picture{};
        picture.mainImage = getRomanImage(kMillJob, kFinishedDirection);
        picture.layers[kMillWheelLayer] = getRomanImage(kMillJob, kMillWheelDirection, i);
        isEveryWheelFrameCustom = isEveryWheelFrameCustom && replaceBuildingImages(picture, pack) &&
                                  getImageNumber(picture.layers[kMillWheelLayer]) >= kFirstCustomImageNumber &&
                                  isDecodedWithinItsRows(picture.layers[kMillWheelLayer], picture.palette);
    }
    check(isEveryWheelFrameCustom, "every mill wheel frame is Egyptian");
    bool isEveryAnimalFrameCustom = true;
    for (int i = 0; i < kAnimalCount * (kLastAnimalFrame + 1); ++i) {
        const int frame = i % (kLastAnimalFrame + 1);
        GameObjectPicture ranch{};
        ranch.mainImage = getRomanImage(kAnimalRanchJob, kFinishedDirection);
        ranch.layers[0] = getRomanImage(kAnimalRanchJob, kFirstAnimalDirection + i / (kLastAnimalFrame + 1), frame);
        isEveryAnimalFrameCustom = isEveryAnimalFrameCustom && replaceBuildingImages(ranch, pack) &&
                                   ranch.layers[0] != nullptr &&
                                   getImageNumber(ranch.layers[0]) >= kFirstCustomImageNumber &&
                                   isDecodedWithinItsRows(ranch.layers[0], ranch.palette);
    }
    check(isEveryAnimalFrameCustom, "every animal in the ranch is a pig");
}

void testFlagOfProductionBuilding(const RacePack& pack) {
    std::puts("-- flag of the mill");
    GameObjectPicture mill{};
    mill.mainImage = getRomanImage(kMillJob, kFinishedDirection);
    mill.flagPosition = {-7, -161};
    check(replaceBuildingImages(mill, pack) && mill.flagPosition == PicturePosition{-34, -104},
          "flag stands on the roof of the Egyptian mill");
}

void testProductionBuilding(int job) {
    std::printf("-- building %d\n", job);
    const auto finished = getPicture(2, static_cast<uint16_t>(job), kFinishedFlags);
    const auto construction = getPicture(2, static_cast<uint16_t>(job), kConstructionFlags);
    const auto roman = getPicture(1, static_cast<uint16_t>(job), kFinishedFlags);
    check(getImageNumber(finished.mainImage) >= kFirstCustomImageNumber &&
              getImageNumber(construction.constructionImage) >= kFirstCustomImageNumber &&
              std::memcmp(finished.mainImage, construction.constructionImage, 4) == 0,
          "player 2 has Egyptian images of equal size");
    check(getImageNumber(roman.mainImage) < kFirstCustomImageNumber, "player 1 keeps the Roman building");
    check(isDecodedWithinItsRows(finished.mainImage, finished.palette) &&
              isDecodedWithinItsRows(construction.constructionImage, finished.palette),
          "game decoder stops after both images");
}

void testPlacement() {
    const auto custom = getPicture(2, kBigTowerJob, kFinishedAndFrontWallFlags);
    check(custom.flagPosition == kEgyptianFlagPosition, "player 2 flag is moved");
    check(custom.settlers[0].position == kEgyptianFirstArcherPosition, "player 2 archer is moved");
    check(custom.settlers[1].position == kWalkingSoldierPosition, "soldier at another position is left alone");
    const auto roman = getPicture(1, kBigTowerJob, kFinishedAndFrontWallFlags);
    check(roman.flagPosition == kRomanFlagPosition && roman.settlers[0].position == kRomanFirstArcherPosition,
          "player 1 flag and archer stay in place");
}

void setLocalPlayer(int playerNumber) {
    std::memcpy(gameImage + kLocalPlayerAddress, &playerNumber, sizeof(playerNumber));
}

void* getCallTarget(uintptr_t callAddress) {
    const uint8_t* call = gameImage + callAddress;
    return const_cast<uint8_t*>(call) + 5 + readAt<int32_t>(call, 1);
}

struct InterfaceFiles {
    std::vector<uint8_t> images, frames, palettes, paletteIndex;

    explicit InterfaceFiles(const std::string& basePath)
        : images(readFile(basePath + ".gfx")), frames(readFile(basePath + ".gil")),
          palettes(readFile(basePath + ".pa6")), paletteIndex(readFile(basePath + ".pil")) {
        resolveOffsets(frames, images);
        resolveOffsets(paletteIndex, palettes);
    }
};

struct InterfacePicture {
    const uint8_t* image;
    const uint16_t* palette;
};

InterfacePicture getInterfacePicture(std::vector<uint8_t>& manager, int playerNumber, int pictureIndex) {
    setLocalPlayer(playerNumber);
    InterfacePicture picture{};
    using GetPicture = void(__fastcall*)(void*, void*, InterfacePicture*, int);
    readAt<GetPicture>(gameImage, kInterfacePictureVtableEntryAddress)(manager.data(), nullptr, &picture,
                                                                       pictureIndex);
    return picture;
}

void testInterfacePictures(std::vector<uint8_t>& manager, InterfaceFiles& files, const RacePack& pack) {
    std::puts("-- interface pictures");
    const uint32_t pictureCount = (files.frames.size() - kGraphicsFileHeaderSize) / 4;
    writeAt(manager.data(), 0x34C + kRomanInterfaceFile * 8, files.frames.data());
    writeAt(manager.data(), 0x350 + kRomanInterfaceFile * 8, pictureCount);
    writeAt(manager.data(), 0x2A4 + kRomanInterfaceFile * 4, files.paletteIndex.data());
    writeAt(manager.data(), 0xC98, kRomanInterfaceFile);
    int replacedCount = 0;
    bool isEveryPictureValid = true;
    for (uint32_t i = 0; i < pictureCount; ++i) {
        const auto original = getInterfacePicture(manager, 1, i);
        const auto custom = getInterfacePicture(manager, 2, i);
        if (custom.image != original.image) {
            ++replacedCount;
            isEveryPictureValid = isEveryPictureValid && std::memcmp(custom.image, original.image, 9) == 0 &&
                                  isInterfacePictureValid(custom.image, custom.palette);
        }
    }
    std::printf("      %d pictures replaced\n", replacedCount);
    check(replacedCount > 100 && isEveryPictureValid, "pictures keep their size and the game can decode them");
    const auto original = getInterfacePicture(manager, 1, kBakeryMenuPicture);
    check(isInterfacePictureValid(original.image, original.palette),
          "the test decodes the original picture as well");
    check(getInterfacePicture(manager, 2, kUncoveredPanelPicture).image ==
              getInterfacePicture(manager, 1, kUncoveredPanelPicture).image, "a picture that is not in the pack stays Roman");
    check(pack.findInterfacePicture(kRomanInterfaceFile + 1, kBakeryMenuPicture) == nullptr,
          "pictures of other interface files stay");
}

int drawnPreviewCount = 0;

void __cdecl countDrawnPreview(void*) {
    ++drawnPreviewCount;
}

// Lets a piece of the game's code jump to a test function until the object is destroyed.
class TemporaryJump {
public:
    TemporaryJump(uintptr_t address, void* target) : code_(gameImage + address) {
        std::memcpy(originalCode_, code_, sizeof(originalCode_));
        code_[0] = 0xE9;
        writeAt(code_, 1, static_cast<int32_t>(static_cast<uint8_t*>(target) - (code_ + sizeof(originalCode_))));
    }
    TemporaryJump(const TemporaryJump&) = delete;
    TemporaryJump& operator=(const TemporaryJump&) = delete;
    ~TemporaryJump() { std::memcpy(code_, originalCode_, sizeof(originalCode_)); }

private:
    uint8_t* code_;
    uint8_t originalCode_[5];
};

const uint8_t* getPreviewImage(int playerNumber, int job) {
    const TemporaryJump jump(kDrawPreviewAddress, &countDrawnPreview);
    setLocalPlayer(playerNumber);
    uint8_t preview[0x40] = {};
    writeAt(preview, 0x0C, getRomanImage(job, kFinishedDirection));
    reinterpret_cast<void(__cdecl*)(void*)>(getCallTarget(kPreviewCallAddress))(preview);
    return readAt<const uint8_t*>(preview, 0x0C);
}

void testPlacementPreview() {
    std::puts("-- placement preview");
    const uint8_t* roman = getRomanImage(kBakeryJob, kFinishedDirection);
    check(getImageNumber(getPreviewImage(2, kBakeryJob)) >= kFirstCustomImageNumber, "player 2 previews Egyptian");
    check(getPreviewImage(1, kBakeryJob) == roman, "player 1 previews Roman");
    check(drawnPreviewCount == 2, "the game's drawing function still runs");
}

int originalClickResult = 0;

int __stdcall returnOriginalClick(int, int) {
    return originalClickResult;
}

void __cdecl storeScreenPosition(int tileX, int tileY, int32_t* x, int32_t* y) {
    const auto zoom = readAt<float>(gameImage, kZoomAddress);
    *x = static_cast<int32_t>((24 * tileX - 12 * tileY) * zoom);
    *y = static_cast<int32_t>(12 * tileY * zoom);
}

// Takes the tile in ecx and edx like the game's function, whose caller removes the other arguments.
__declspec(naked) void getFlatScreenPosition() {
    __asm {
        push dword ptr [esp + 8]
        push dword ptr [esp + 8]
        push edx
        push ecx
        call storeScreenPosition
        add esp, 16
        ret
    }
}

struct ClickScene {
    std::vector<uint16_t> objectMap = std::vector<uint16_t>(kTestMapSize * kTestMapSize);
    FakeBuilding back;
    FakeBuilding front;
    FakeBuilding soldier;

    ClickScene(int playerNumber, float zoom)
        : back(playerNumber, kBakeryJob, nullptr), front(playerNumber, kBakeryJob, nullptr),
          soldier(playerNumber, 0, nullptr) {
        setLocalPlayer(playerNumber);
        writeAt(gameImage, kZoomAddress, zoom);
        writeAt(gameImage, kMapSizeAddress, kTestMapSize);
        writeAt(gameImage, kObjectMapAddress, objectMap.data());
        back.bytes[0x0A] = 8;
        front.bytes[0x0A] = 8;
        soldier.bytes[0x0A] = 1;
        place(kBackBuildingNumber, back, kTestTile);
        writeAt(gameImage, kObjectTableAddress + kSoldierNumber * 4, soldier.bytes);
        getPicture(playerNumber, kBakeryJob, kFinishedFlags, kBackBuildingNumber);
        getPicture(playerNumber, kBakeryJob, kFinishedFlags, kFrontBuildingNumber);
    }

    void place(uint16_t objectNumber, FakeBuilding& building, int tileY) {
        writeAt(gameImage, kObjectTableAddress + objectNumber * 4, building.bytes);
        objectMap[tileY * kTestMapSize + kTestTile] = objectNumber;
    }
};

int click(uintptr_t callAddress, int originalResult, int tileX, int tileY) {
    const TemporaryJump originalJump(kFindClickedObjectAddress, &returnOriginalClick);
    const TemporaryJump screenJump(kGetScreenPositionAddress, &getFlatScreenPosition);
    originalClickResult = originalResult;
    return reinterpret_cast<int(__stdcall*)(int, int)>(getCallTarget(callAddress))(tileX, tileY);
}

// The dome is 84 pixels above the building's map point: seven rows up, and three and a half tiles left.
constexpr int kDomeColumn = kTestTile - 4;
constexpr int kDomeRow = kTestTile - 7;

void testClicks() {
    std::puts("-- clicks");
    for (const uintptr_t callAddress : kFindClickedObjectCallAddresses) {
        for (const float zoom : {0.5F, 1.0F, 2.0F}) {
            ClickScene scene(2, zoom);
            check(click(callAddress, 0, kDomeColumn, kDomeRow) == kBackBuildingNumber, "dome of the bakery is clickable");
            check(click(callAddress, 0, kTestTile + 12, kTestTile) == 0, "ground beside the bakery is not");
            check(click(callAddress, kSoldierNumber, kDomeColumn, kDomeRow) == kSoldierNumber, "soldiers come first");
            scene.place(kFrontBuildingNumber, scene.front, kTestTile + 1);
            check(click(callAddress, kBackBuildingNumber, kTestTile, kTestTile) == kFrontBuildingNumber,
                  "the building in front wins");
        }
    }
    const ClickScene romanScene(1, 1.0F);
    check(click(kFindClickedObjectCallAddresses[0], 0, kDomeColumn, kDomeRow) == 0, "player 1 clicks are unchanged");
    const ClickScene edgeScene(2, 1.0F);
    check(click(kFindClickedObjectCallAddresses[0], 0, 0, 0) == 0, "clicks at the map's corner are safe");
    check(click(kFindClickedObjectCallAddresses[0], 0, kTestMapSize - 1, kTestMapSize - 1) == 0,
          "clicks at the opposite corner are safe");
}

PicturePosition startSmoke(FakeBuilding& building) {
    writeAt(gameImage, kObjectTableAddress + kBuildingObjectNumber * 4, building.bytes);
    building.bytes[0x0A] = 8;
    uint8_t role[0x200] = {};
    writeAt(role, 0x06, static_cast<uint16_t>(kBuildingObjectNumber));
    // Without loaded effects, the game's function leaves the position alone.
    writeAt<int16_t>(role, 0x168, 61);
    writeAt<int16_t>(role, 0x16A, -57);
    reinterpret_cast<void(__fastcall*)(void*, void*, int)>(getCallTarget(kSmokeCallAddress))(role, nullptr, 0);
    return {readAt<int16_t>(role, 0x168), readAt<int16_t>(role, 0x16A)};
}

void testSmoke() {
    std::puts("-- smoke");
    FakeBuilding egyptianBakery(2, kBakeryJob, nullptr);
    FakeBuilding romanBakery(1, kBakeryJob, nullptr);
    check(startSmoke(egyptianBakery) == PicturePosition{20, -70}, "player 2 smoke rises from the Egyptian chimney");
    check(startSmoke(romanBakery) == PicturePosition{61, -57}, "player 1 smoke stays");
}

struct FakeTaskNode {
    FakeTaskNode* next;
    FakeTaskNode* previous;
    uint8_t task[0x18];
};

struct WorkerPlace {
    int16_t x;
    int16_t y;
    float pixelX;
    int8_t direction;
    bool isHidden;
};

struct WorkerJob {
    int building;
    uint32_t stepCount;
};

constexpr WorkerJob kButcherJob{8, 8};
constexpr WorkerJob kTempleServantJob{43, 22};

// The task itself wants a visible settler.
WorkerPlace startStep(int playerNumber, const WorkerJob& job, int stepIndex, uint8_t taskType) {
    FakeBuilding building(playerNumber, static_cast<uint16_t>(job.building), nullptr);
    building.bytes[0x0A] = 8;
    writeAt(gameImage, kObjectTableAddress + kBuildingObjectNumber * 4, building.bytes);
    std::vector<FakeTaskNode> nodes(job.stepCount + 1);
    for (uint32_t i = 0; i <= job.stepCount; ++i) {
        nodes[i].next = &nodes[(i + 1) % (job.stepCount + 1)];
    }
    struct { FakeTaskNode* end; uint32_t size; } list{nodes.data(), job.stepCount};
    uint8_t* task = nodes[stepIndex + 1].task;
    task[0x04] = taskType;
    task[0x06] = 1;
    writeAt<int16_t>(task, 0x0A, -1);
    writeAt<int16_t>(task, 0x0C, 2);
    task[0x14] = 1;
    uint8_t settler[0x60] = {};
    writeAt<void*>(settler, 0x50, &list);
    uint8_t role[0x40] = {};
    writeAt(role, 0, gameImage + kHouseWorkerVtableAddress);
    writeAt(role, 0x20, static_cast<uint16_t>(kBuildingObjectNumber));
    uint8_t* settlerBytes = settler;
    uint8_t* roleBytes = role;
    const void* code = gameImage + kStartStepAddress;
    std::swap(gameImage[kAfterStartStepAddress], temporaryReturn);
    __asm {
        push ebx
        push esi
        push edi
        mov esi, settlerBytes
        mov ebx, roleBytes
        mov edi, task
        call code
        pop edi
        pop esi
        pop ebx
    }
    std::swap(gameImage[kAfterStartStepAddress], temporaryReturn);
    return {readAt<int16_t>(role, 0x0E), readAt<int16_t>(role, 0x10), readAt<float>(role, 0x24),
            readAt<int8_t>(settler, 0x40), (readAt<uint32_t>(settler, 0x14) & kVisibleFlag) == 0};
}

void testWorkerSteps() {
    std::puts("-- worker steps");
    const auto custom = startStep(2, kButcherJob, kButcherPutStep, 1);
    check(custom.x == 4 && custom.y == 3 && custom.pixelX == 60.0f && custom.direction == 1 && !custom.isHidden,
          "player 2 butcher puts the meat down beside its pile");
    const auto walking = startStep(2, kButcherJob, 0, 0);
    check(walking.x == 3 && walking.y == 2 && walking.pixelX == 0.0f, "walking starts from the present place");
    const auto roman = startStep(1, kButcherJob, kButcherPutStep, 1);
    check(roman.x == -1 && roman.y == 2 && roman.pixelX == 0.0f && roman.direction == 1 && !roman.isHidden,
          "player 1 butcher is unchanged");
    check(!startStep(2, kTempleServantJob, 5, 1).isHidden && !startStep(2, kTempleServantJob, 6, 0).isHidden &&
              startStep(2, kTempleServantJob, 7, 0).isHidden && startStep(2, kTempleServantJob, 12, 1).isHidden,
          "player 2 temple servant fetches the beer and disappears inside");
    check(!startStep(1, kTempleServantJob, 7, 0).isHidden, "player 1 temple servant stays outside");
}

void testCustomBuilding(uint16_t job, uint16_t firstImageNumber, const char* name) {
    std::printf("-- %s\n", name);
    const auto originalFinished = getPicture(1, job, kFinishedAndFrontWallFlags);
    const auto finished = getPicture(2, job, kFinishedAndFrontWallFlags);
    check(getImageNumber(finished.mainImage) == firstImageNumber + 1, "player 2 finished building is Egyptian");
    check(finished.palette != originalFinished.palette, "player 2 building uses the Egyptian palette");
    check(getImageNumber(finished.layers[5]) == firstImageNumber + 2, "player 2 front wall is Egyptian");

    const auto construction = getPicture(2, job, kConstructionFlags);
    check(getImageNumber(construction.mainImage) == firstImageNumber + 1 &&
              getImageNumber(construction.constructionImage) == firstImageNumber,
          "player 2 construction site is Egyptian");
    testImageEndings(job);
}

struct PlayedSample {
    const uint8_t* data;
    uint32_t size;
    int volume;
};

PlayedSample playedSample{};
std::string openedMusic;

// Stand in for the functions of the sound library, which isn't loaded here.
int __stdcall recordSample(const uint8_t* data, int, uint32_t size, int volume, int, int, int) {
    playedSample = {data, size, volume};
    return 1;
}

void* __stdcall recordMusic(void*, const char* path, int32_t) {
    openedMusic = path;
    return &openedMusic;
}

// Makes the same call as the game, which has the number of the sound in edi.
void playSampleThroughGame(int soundNumber, const uint8_t* data) {
    const uint8_t* call = gameImage + kPlaySampleCallAddress;
    const void* target = call + 5 + readAt<int32_t>(call, 1);
    constexpr int kVolume = 90;
    __asm {
        push edi
        mov edi, soundNumber
        push 0
        push 0
        push 0
        push kVolume
        push kOriginalSampleSize
        push 1
        push data
        call target
        pop edi
    }
}

void testSounds() {
    std::puts("-- sounds");
    check(replaceWithJump(gameImage + kPlaySampleAddress, 6, &recordSample), "sample player is replaced for the test");
    const uint8_t original[kOriginalSampleSize] = {};
    writeAt<int32_t>(gameImage, kLocalPlayerAddress, 2);
    playSampleThroughGame(kAxeSound, original);
    check(playedSample.data != original && std::memcmp(playedSample.data, "RIFF", 4) == 0 && playedSample.volume == 90,
          "player 2 hears the Egyptian axe at the original volume");
    check(readAt<uint32_t>(playedSample.data, 4) + 8 == playedSample.size, "the sound is a complete WAV file");
    playSampleThroughGame(kRainSound, original);
    check(playedSample.data == original && playedSample.size == kOriginalSampleSize, "other sounds stay the same");
    writeAt<int32_t>(gameImage, kLocalPlayerAddress, 1);
    playSampleThroughGame(kAxeSound, original);
    check(playedSample.data == original, "player 1 hears the Roman axe");
}

std::string openMusicThroughGame(int playerNumber, const char* path) {
    writeAt<int32_t>(gameImage, kLocalPlayerAddress, playerNumber);
    readAt<decltype(&recordMusic)>(gameImage, kOpenStreamEntryAddress)(nullptr, path, 0);
    return openedMusic;
}

void testMusic() {
    std::puts("-- music");
    const char* romanTrack = "snd/Romans_Settle_01.MP3";
    const char* darkTrack = "snd/dark_tribe_01.mp3";
    check(openMusicThroughGame(1, romanTrack) == romanTrack, "player 1 hears Roman music");
    check(openMusicThroughGame(2, romanTrack).ends_with("Theme\\Track05.mp3"), "player 2 hears Egyptian music");
    check(openMusicThroughGame(2, darkTrack) == darkTrack, "music of the dark tribe stays the same");
}

void testUnits(const RacePack& pack, const std::string& graphicsDirectory) {
    std::puts("-- units");
    const auto settlers = readFile(graphicsDirectory + "\\20.gfx");
    const auto frames = readFile(graphicsDirectory + "\\20.gil");
    const uint8_t* carrier = settlers.data() + readAt<uint32_t>(frames.data(), kGraphicsFileHeaderSize + 4 * kFirstCarrierFrame);
    check(readAt<uint32_t>(carrier, 4) == kFirstCarrierImageNumber, "the walking carrier is where it is expected");
    const ReplacementImage* replacement = findReplacementForUnit(carrier, pack);
    check(replacement != nullptr && readAt<uint32_t>(replacement->data.data(), 4) >= kFirstCustomSettlerNumber,
          "the carrier is replaced by an Egyptian");
    GameObjectPicture picture{};
    picture.settlers[1].image = carrier;
    replaceSettlersInBuilding(picture, pack);
    check(replacement != nullptr && picture.settlers[1].image == replacement->data.data(),
          "a settler inside a building is replaced");
    check(findReplacementForUnit(nullptr, pack) == nullptr, "an invisible settler stays invisible");
}

void testRaceSteps() {
    std::puts("-- race steps");
    const std::vector<int> baseRaces = {0, 4};
    check(prepareRaceStep({2}, true, baseRaces) == RaceChoice{2}, "a step between the game's races stays the game's");
    check(prepareRaceStep({kRandomRace}, true, {}) == RaceChoice{kRandomRace}, "nothing changes without custom races");
    check(prepareRaceStep({kRandomRace}, true, baseRaces) == RaceChoice{5, 0}, "the first custom race follows random");
    check(prepareRaceStep({0, 0}, true, baseRaces) == RaceChoice{3, 1}, "the second custom race follows the first");
    check(prepareRaceStep({4, 1}, true, baseRaces) == RaceChoice{5}, "the Romans follow the last custom race");
    check(prepareRaceStep({0}, false, baseRaces) == RaceChoice{5, 1}, "backwards, the last custom race follows the Romans");
    check(prepareRaceStep({4, 1}, false, baseRaces) == RaceChoice{1, 0}, "backwards, the first follows the second");
    check(prepareRaceStep({0, 0}, false, baseRaces) == RaceChoice{0}, "backwards, random follows the first");
}

// The parts of the game's memory that its own code needs to change a player's race in the menu.
__declspec(naked) void returnAtOnce() {
    __asm ret
}

struct FakeGameMenu {
    static constexpr int kPlayerCount = 3;
    uint8_t settings[0x5AC] = {};
    uint8_t host[0x100] = {};

    FakeGameMenu() {
        writeAt<int32_t>(settings, 0x338, kPlayerCount);
        std::memset(settings + 0x3C3, 1, kPlayerCount);
        writeAt<uint8_t*>(gameImage, kGameSettingsPointerAddress, settings);
        writeAt<uint8_t*>(gameImage, kGameHostPointerAddress, host);
    }
    ~FakeGameMenu() {
        writeAt<uint8_t*>(gameImage, kGameSettingsPointerAddress, nullptr);
        writeAt<uint8_t*>(gameImage, kGameHostPointerAddress, nullptr);
    }

    int getRace(int slot) const { return readAt<int32_t>(settings, 0x18C + 4 * slot); }

    void step(int slot, int direction) {
        int32_t change[] = {slot, 1, direction};
        using ChangeSetting = bool(__fastcall*)(void*, void*, int32_t*);
        readAt<ChangeSetting>(gameImage, kChangeSettingReferenceAddress)(nullptr, nullptr, change);
    }

    int getShownSymbol(int slot) const {
        return readAt<const int32_t*>(gameImage, kSymbolTableReferenceAddress)[copyRaceToScreen(slot)];
    }

private:
    // Runs the game's own instructions for one player's row.
    static int copyRaceToScreen(int slot) {
        const TemporaryJump jump(kCopyRaceToScreenEnd, &returnAtOnce);
        const void* start = gameImage + kCopyRaceToScreenStart;
        const int raceOffset = 0x268 + 4 * slot;
        uint8_t row[0x40] = {};
        uint8_t* rowAddress = row;
        __asm {
            push ebx
            push esi
            push edi
            mov edi, slot
            mov ebx, raceOffset
            mov esi, rowAddress
            mov ecx, start
            call ecx
            pop edi
            pop esi
            pop ebx
        }
        return readAt<int32_t>(row, 0x1C);
    }
};

void callThroughGame(uintptr_t callAddress, const void* argument, int slot) {
    const void* target = getCallTarget(callAddress);
    __asm {
        push edi
        mov edi, slot
        mov ecx, argument
        call target
        pop edi
    }
}

struct FakeGameText {
    const wchar_t* text;
    uint32_t unused[3] = {};
    uint32_t length;
    uint32_t capacity;

    explicit FakeGameText(const wchar_t* path)
        : text(path), length(static_cast<uint32_t>(std::wcslen(path))), capacity(length) {}
};

void startGameWithMenu(const FakeGameMenu& menu) {
    const TemporaryJump jump(kAddPlayerAddress, &returnAtOnce);
    for (int slot = 0; slot < FakeGameMenu::kPlayerCount; ++slot) {
        writeAt<int32_t>(gameImage, kAddedPlayerCountAddress, slot);
        callThroughGame(kAddPlayerCallAddress, reinterpret_cast<const void*>(menu.getRace(slot)), slot);
    }
}

void callWithSave(uintptr_t callAddress, uintptr_t functionAddress, const wchar_t* path) {
    const TemporaryJump jump(functionAddress, &returnAtOnce);
    const FakeGameText text(path);
    callThroughGame(callAddress, &text, 0);
}

bool isEgyptian(int playerNumber) {
    return getImageNumber(getPicture(playerNumber, kBakeryJob, kFinishedFlags).mainImage) >= kFirstCustomImageNumber;
}

__declspec(naked) void returnPushedValue() {
    __asm {
        pop eax
        ret
    }
}

// The army page keeps the player's number in esi, the economy page in ebx.
int getStatisticsSymbol(uintptr_t address, int playerNumber, int race) {
    const TemporaryJump jump(address + kPushFromTableSize, &returnPushedValue);
    const void* code = gameImage + address;
    int symbol = 0;
    __asm {
        push ebx
        push esi
        mov ebx, playerNumber
        mov esi, playerNumber
        mov eax, race
        mov ecx, code
        call ecx
        pop esi
        pop ebx
        mov symbol, eax
    }
    return symbol;
}

struct FakeJob {
    uint32_t fields[0x20] = {};
    void* getSteps() { return fields + 8; }
};

const void* cancelledJob = nullptr;
int32_t cancelledJobError = 0;
const void* steppedJob = nullptr;

void __fastcall recordCancelledJob(const void* job, void*, const int32_t* error) {
    cancelledJob = job;
    cancelledJobError = error[0];
}

void __fastcall createNoServiceText(void**, void*, const char*) {}

void __fastcall recordJobStep(const void*, void*, const void* job) {
    steppedJob = job;
}

void runJobStepThroughGame(FakeJob& job) {
    const TemporaryJump stepJump(kRunJobStepAddress, &recordJobStep);
    const TemporaryJump cancelJump(kFailJobAddress, &recordCancelledJob);
    const TemporaryJump textJump(kCreateServiceTextAddress, &createNoServiceText);
    cancelledJob = nullptr;
    steppedJob = nullptr;
    reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(
        const_cast<void*>(static_cast<const void*>(getCallTarget(kRunJobStepCallAddress))))(job.getSteps(), nullptr, &job);
}

void testJobsWithoutStep() {
    FakeJob job;
    runJobStepThroughGame(job);
    check(cancelledJob == &job && cancelledJobError == 0xFFFE && steppedJob == nullptr,
          "an online job without a step is cancelled");
    for (const int stepField : {8, 10}) {
        FakeJob runningJob;
        runningJob.fields[stepField] = 1;
        runJobStepThroughGame(runningJob);
        check(steppedJob == &runningJob && cancelledJob == nullptr, "an online job with a step still runs");
    }
}

__declspec(naked) void pushFourArgumentsAndEnterCode() {
    __asm {
        push 1
        push 0
        push 2
        push 0
        jmp edx
    }
}

// Runs the game's code from where it has pushed four arguments until right after the call.
int sendPlayerChange(const void* connection) {
    const TemporaryJump jump(kAfterSendPlayerChangeAddress, &returnAtOnce);
    const void* code = gameImage + kSendPlayerChangeAddress;
    uint8_t players[0x100] = {};
    const uint8_t* playersAddress = players;
    int stackDifference = 0;
    __asm {
        push ebx
        push esi
        push edi
        mov esi, esp
        mov edx, code
        mov ecx, connection
        mov eax, playersAddress
        xor edi, edi
        xor ebx, ebx
        call pushFourArgumentsAndEnterCode
        sub esi, esp
        add esp, esi
        mov stackDifference, esi
        pop edi
        pop esi
        pop ebx
    }
    return stackDifference;
}

int sentPlayerChangeCount = 0;

void __fastcall recordPlayerChange(const void*, void*, int, int, int message, int, int, int, int) {
    sentPlayerChangeCount += message == 0xC21 ? 1 : 0;
}

void testCrashGuard() {
    std::puts("-- crash guard");
    testJobsWithoutStep();
    check(sendPlayerChange(nullptr) == 0 && sentPlayerChangeCount == 0, "a player change without network sends nothing");
    const void* methods[9] = {};
    methods[8] = reinterpret_cast<const void*>(&recordPlayerChange);
    const void* const* connection = methods;
    check(sendPlayerChange(&connection) == 0 && sentPlayerChangeCount == 1, "a player change with network is still sent");
}

void testStatistics() {
    for (const uintptr_t address : {kArmyPageSymbolAddress, kEconomyPageSymbolAddress}) {
        check(getStatisticsSymbol(address, 1, 0) == kFirstRaceSymbolNumber, "the statistics show the Egyptian symbol");
        check(getStatisticsSymbol(address, 2, 0) == kRomanSymbolPicture, "the statistics keep the Roman symbol");
        check(getStatisticsSymbol(address, 2, 2) == 32, "the statistics keep the Maya symbol");
    }
}

// -- start menu: the player's own place and random races

constexpr uintptr_t kFindLocalSlotAddress = 0x10A250;
constexpr uintptr_t kGameLogicPointerAddress = 0x10540B8;
constexpr uintptr_t kNetworkPointerAddress = 0x1054100;
constexpr uintptr_t kDrawRandomRacesAddress = 0x11D390;
constexpr uintptr_t kGameRandomAddress = 0x996B7F;

struct FakeNetwork {
    uint8_t network[0xA40] = {};
    uint8_t connection[0x40] = {};

    FakeNetwork() {
        writeAt<uint8_t*>(gameImage, kNetworkPointerAddress, network);
        writeAt<uint8_t*>(gameImage, kGameLogicPointerAddress, network);
    }
    ~FakeNetwork() {
        writeAt<uint8_t*>(gameImage, kNetworkPointerAddress, nullptr);
        writeAt<uint8_t*>(gameImage, kGameLogicPointerAddress, nullptr);
    }

    void connect(int32_t identity) {
        writeAt<int32_t>(connection, 0x20, identity);
        writeAt<uint8_t*>(network, 0xA30, connection);
    }
};

int findLocalSlot() {
    using FindLocalSlot = int8_t(__cdecl*)();
    return reinterpret_cast<FindLocalSlot>(gameImage + kFindLocalSlotAddress)();
}

void setIdentities(FakeGameMenu& menu, const std::array<int32_t, FakeGameMenu::kPlayerCount>& identities) {
    std::memcpy(menu.settings + 0xD8, identities.data(), sizeof(identities));
}

// Runs before the plugin starts, so it shows the fault of the game itself.
void testOriginalLocalSlot() {
    FakeNetwork network;
    FakeGameMenu menu;
    setIdentities(menu, {-1, -1, 0});
    check(findLocalSlot() == 0, "unmodified game looks for the player in the wrong place");
}

void testLocalSlot() {
    std::puts("-- own place in the start menu");
    {
        FakeNetwork network;
        FakeGameMenu menu;
        setIdentities(menu, {0, -1, -1});
        check(findLocalSlot() == 0, "the player is found in the first place");
        setIdentities(menu, {-1, -1, 0});
        check(findLocalSlot() == 2, "the player is found after changing to the third place");
        network.connect(77);
        setIdentities(menu, {5, 77, 0});
        check(findLocalSlot() == 1, "a connected player is found by the network identity");
        setIdentities(menu, {5, 6, 0});
        check(findLocalSlot() == 0, "an unknown player still counts as the first");
    }
    check(findLocalSlot() == -1, "without a game there is no place");
}

int __cdecl returnThree() {
    return 3;
}

void drawRandomRaces(bool mayDrawRaces) {
    const TemporaryJump jump(kGameRandomAddress, &returnThree);
    std::vector<uint8_t> screen(0x4300);
    screen[0x4204] = mayDrawRaces ? 1 : 0;
    using DrawRandomRaces = void(__fastcall*)(void*);
    reinterpret_cast<DrawRandomRaces>(gameImage + kDrawRandomRacesAddress)(screen.data());
}

// Player 2 is random, player 1 a chosen Viking. Returns how often player 2 got the Egyptians.
int countRandomEgyptians(FakeGameMenu& menu, int drawCount) {
    int egyptianCount = 0;
    for (int i = 0; i < drawCount; ++i) {
        callThroughGame(kDestroySettingsCallAddress, menu.settings, 0);
        writeAt<int32_t>(menu.settings, 0x18C, 1);
        writeAt<int32_t>(menu.settings, 0x190, kRandomRace);
        drawRandomRaces(true);
        const bool isEgyptian = menu.getShownSymbol(1) == kFirstRaceSymbolNumber;
        egyptianCount += isEgyptian ? 1 : 0;
        check(menu.getRace(0) == 1 && menu.getRace(1) != kRandomRace, "only the random player gets a new race");
    }
    return egyptianCount;
}

void testRandomRaces() {
    std::puts("-- random races");
    constexpr int kDrawCount = 400;
    FakeNetwork network;
    FakeGameMenu menu;
    const int egyptianCount = countRandomEgyptians(menu, kDrawCount);
    std::printf("%d of %d random players are Egyptian\n", egyptianCount, kDrawCount);
    check(egyptianCount > kDrawCount / 8 && egyptianCount < kDrawCount * 3 / 8, "one of four random players is Egyptian");
    network.connect(77);
    check(countRandomEgyptians(menu, kDrawCount) == 0, "a network game draws only the game's own races");
    writeAt<int32_t>(menu.settings, 0x190, kRandomRace);
    drawRandomRaces(false);
    check(menu.getRace(1) == kRandomRace, "a guest in a network game draws nothing");
    check(pickCustomRace(3, 4) == kNoCustomRace && pickCustomRace(4, 4) == 0 && pickCustomRace(6, 4) == 2,
          "every custom race has its own number");
}

void testRaceMenu(std::vector<uint8_t>& manager, const std::string& graphicsDirectory, const std::string& racesDirectory) {
    std::puts("-- race menu");
    DeleteFileA((racesDirectory + "\\SavedRaces.ini").c_str());
    FakeGameMenu menu;
    check(menu.getShownSymbol(0) == kRomanSymbolPicture, "the menu starts with the Romans");
    menu.step(0, kStepForward);
    check(menu.getRace(0) == 1, "the Vikings still follow the Romans");
    menu.step(0, kStepBackward);
    menu.step(0, kStepBackward);
    check(menu.getRace(0) == 0 && menu.getShownSymbol(0) == kFirstRaceSymbolNumber, "one step back leads to the Egyptians");
    menu.step(0, kStepBackward);
    check(menu.getRace(0) == kRandomRace, "the next step back leads to random");
    menu.step(0, kStepForward);
    check(menu.getRace(0) == 0 && menu.getShownSymbol(0) == kFirstRaceSymbolNumber, "the Egyptians follow random");
    check(menu.getShownSymbol(1) == kRomanSymbolPicture, "the other player stays Roman");
    menu.step(0, kStepForward);
    check(menu.getRace(0) == 0 && menu.getShownSymbol(0) == kRomanSymbolPicture, "the Romans follow the Egyptians");
    menu.step(0, kStepBackward);
    menu.step(2, kStepBackward);

    InterfaceFiles menuFiles(graphicsDirectory + "\\" + std::to_string(kMenuInterfaceFile));
    writeAt(manager.data(), 0x34C + kMenuInterfaceFile * 8, menuFiles.frames.data());
    writeAt(manager.data(), 0x350 + kMenuInterfaceFile * 8, static_cast<uint32_t>((menuFiles.frames.size() - kGraphicsFileHeaderSize) / 4));
    writeAt(manager.data(), 0x2A4 + kMenuInterfaceFile * 4, menuFiles.paletteIndex.data());
    writeAt(manager.data(), 0xC98, kMenuInterfaceFile);
    const auto roman = getInterfacePicture(manager, 1, kRomanSymbolPicture);
    const auto symbol = getInterfacePicture(manager, 1, kFirstRaceSymbolNumber);
    check(symbol.image != roman.image && std::memcmp(symbol.image, roman.image, 9) == 0 &&
          isInterfacePictureValid(symbol.image, symbol.palette), "the Egyptian symbol is as large as the Roman one");
    check(getInterfacePicture(manager, 1, kFirstRaceSymbolNumber + 1).image == roman.image,
          "a missing symbol falls back to the Roman one");

    startGameWithMenu(menu);
    check(isEgyptian(1) && !isEgyptian(2) && isEgyptian(3), "the players get the races from the menu");
    testStatistics();
    callWithSave(kSaveGameCallAddress, kSaveGameAddress, L"Save\\My game [1].sav");
    callThroughGame(kDestroySettingsCallAddress, menu.settings, 0);
    startGameWithMenu(menu);
    check(!isEgyptian(1) && !isEgyptian(3), "a new menu starts without custom races");
    callWithSave(kLoadGameCallAddress, kLoadGameAddress, L"Save\\My game [1].sav");
    check(isEgyptian(1) && !isEgyptian(2) && isEgyptian(3), "a saved game remembers its races");
    callWithSave(kLoadGameCallAddress, kLoadGameAddress, L"Save\\Old.sav");
    check(!isEgyptian(1) && isEgyptian(2) && !isEgyptian(3), "an older save uses the settings file");
}

// -- beer brewery: game data, building menu, texts, piles and shares of goods

constexpr uintptr_t kReadFileAddress = 0x23A800;
constexpr uintptr_t kReadBuildingInfoCallAddress = 0x137BC6;
constexpr uintptr_t kAllocateAddress = 0x951B34;
constexpr uintptr_t kReleaseAddress = 0x951E45;
constexpr uintptr_t kStoreChosenBuildingAddress = 0xEA282;
constexpr uintptr_t kCountMenuBuildingAddress = 0x13D610;
constexpr size_t kBuildingBeforeButtonOffset = 0x0D;
constexpr uintptr_t kTextEngineVtableEntryAddress = 0xC57DDC;
constexpr uintptr_t kGetTextAddress = 0x129EB0;
constexpr uintptr_t kGetPilePictureAddress = 0x16F690;
constexpr uintptr_t kGetPilePictureCallAddress = 0x1467DE;
constexpr uintptr_t kPictureOnGroundEntryAddress = 0xC5A7D0;
constexpr uintptr_t kGetPictureOnGroundAddress = 0x16F620;
constexpr uintptr_t kGetGoodsPictureAddress = 0x623C0;
constexpr uintptr_t kPileInEdiCallAddress = 0x14B8D1;
constexpr uintptr_t kPileInEbxCallAddress = 0x14D2FB;
constexpr size_t kFirstPileInPictureOffset = 0x218;
constexpr uintptr_t kCreatePileAddress = 0x1708A0;
constexpr uintptr_t kCreatePileCallAddress = 0x134906;
constexpr uintptr_t kListConsumersAddress = 0xC5290;
constexpr uintptr_t kListConsumersCallAddress = 0xD5C98;
constexpr uintptr_t kFindOrAddBuildingAddress = 0xC95B0;
constexpr uintptr_t kFindOrAddGoodAddress = 0xC96D0;
constexpr int kSlaughterhouseJob = 8;
constexpr int kSheepGood = 30;
constexpr uint16_t kFirstSheepPileNumber = 6262;
constexpr int kVineyardJob = 35;
constexpr int kBreweryJob = 39;
constexpr int kTempleJob = 43;
constexpr int kWoodcutterJob = 1;
constexpr int kGrainGood = 16;
constexpr int kLogGood = 22;
constexpr int kWineGood = 37;
constexpr int kVineyardText = 0x44C;
constexpr int kStoneText = 0x690;
constexpr uint16_t kFirstWinePileNumber = 6318;
constexpr int kShareNodeCount = 3;

std::string fakeFile;
int releasedCount = 0;

char* __fastcall readFakeFile(const wchar_t*, size_t* size) {
    *size = fakeFile.size();
    return fakeFile.data();
}

void* __cdecl allocateForTest(size_t size) {
    return std::malloc(size);
}

void __cdecl countRelease(void*) {
    ++releasedCount;
}

std::string readThroughGame(const wchar_t* path) {
    const TemporaryJump readJump(kReadFileAddress, &readFakeFile);
    const TemporaryJump allocateJump(kAllocateAddress, &allocateForTest);
    const TemporaryJump releaseJump(kReleaseAddress, &countRelease);
    size_t size = 0;
    using ReadFileFunction = char*(__fastcall*)(const wchar_t*, size_t*);
    const char* content = reinterpret_cast<ReadFileFunction>(getCallTarget(kReadBuildingInfoCallAddress))(path, &size);
    return {content, size};
}

void testGameData(const std::string& gameDirectory) {
    std::puts("-- game data");
    const auto bytes = readFile(gameDirectory + "\\GameData\\buildingInfo.xml");
    fakeFile.assign(bytes.begin(), bytes.end());
    const std::string text = readThroughGame(L"D:/Settlers/GameData/buildingInfo.xml");
    const size_t roman = text.find("RACE_ROMAN");
    const size_t romanEnd = text.find("</race>", roman);
    const size_t brewery = text.find("BUILDING_MEADMAKERHUT", roman);
    check(brewery < romanEnd && releasedCount == 1, "the brewery is added to the Roman buildings");
    check(text.size() > fakeFile.size() && text.substr(romanEnd) == fakeFile.substr(fakeFile.find("</race>", roman)),
          "the rest of the file stays");
    check(readThroughGame(L"D:/Settlers/GameData/other.xml") == fakeFile && releasedCount == 1,
          "other files are left alone");
}

int chooseThroughGame(int playerNumber, int building) {
    setLocalPlayer(playerNumber);
    uint32_t click[8] = {};
    uint32_t menu[8] = {};
    click[3] = building;
    const TemporaryJump jump(kStoreChosenBuildingAddress + 6, &returnAtOnce);
    const void* code = gameImage + kStoreChosenBuildingAddress;
    __asm {
        push esi
        lea eax, click
        lea esi, menu
        call code
        pop esi
    }
    return static_cast<int>(menu[4]);
}

int getCountedBuilding(int playerNumber, int building) {
    setLocalPlayer(playerNumber);
    uint8_t buttons[0x20] = {};
    writeAt(buttons, 0, building);
    const uint8_t* button = buttons + kBuildingBeforeButtonOffset;
    const TemporaryJump jump(kCountMenuBuildingAddress + 5, &returnAtOnce);
    const void* code = gameImage + kCountMenuBuildingAddress;
    int countedBuilding = 0;
    __asm {
        push esi
        push edi
        mov esi, button
        call code
        mov eax, edi
        pop edi
        pop esi
        mov countedBuilding, eax
    }
    return countedBuilding;
}

const char* __fastcall getFakeText(void*, void*, int) {
    return "original";
}

std::string getTextThroughGame(int playerNumber, int textNumber) {
    setLocalPlayer(playerNumber);
    const TemporaryJump jump(kGetTextAddress, &getFakeText);
    using GetText = const char*(__fastcall*)(void*, void*, int);
    return readAt<GetText>(gameImage, kTextEngineVtableEntryAddress)(nullptr, nullptr, textNumber);
}

void testBreweryInMenu() {
    std::puts("-- brewery in the menu");
    check(chooseThroughGame(2, kVineyardJob) == kBreweryJob, "player 2 builds a brewery in place of a vineyard");
    check(chooseThroughGame(2, kWoodcutterJob) == kWoodcutterJob, "player 2 gets the other buildings as chosen");
    check(chooseThroughGame(1, kVineyardJob) == kVineyardJob, "player 1 builds a vineyard");
    check(getCountedBuilding(2, kVineyardJob) == kBreweryJob, "player 2 menu counts breweries");
    check(getCountedBuilding(1, kVineyardJob) == kVineyardJob, "player 1 menu counts vineyards");
    check(getTextThroughGame(2, kVineyardText) == "Brewery", "player 2 reads Brewery");
    check(getTextThroughGame(2, kStoneText) == "original", "player 2 reads other texts unchanged");
    check(getTextThroughGame(1, kVineyardText) == "original", "player 1 reads the original text");
}

struct FakePilePicture {
    const uint8_t* image;
    const uint16_t* palette;
    PicturePosition position;
};

uint8_t fakePileImage[12] = {46, 0, 42, 0, 19, 0, 23, 0, 1, 6};

void __fastcall fillPilePicture(void*, void*, FakePilePicture* picture) {
    *picture = {fakePileImage, nullptr, {3, 4}};
}

FakePilePicture getPilePictureThroughGame(int playerNumber, int buildingJob, int good, int32_t pileTile) {
    FakeBuilding building(playerNumber, static_cast<uint16_t>(buildingJob), nullptr);
    building.bytes[0x0A] = 8;
    writeAt(building.bytes, 0x18, kBuildingPosition);
    writeAt(gameImage, kObjectTableAddress + kBuildingObjectNumber * 4, building.bytes);
    uint8_t pile[0x60] = {};
    writeAt(pile, 0x18, kBuildingPosition + pileTile);
    pile[0x40] = static_cast<uint8_t>(good);
    writeAt(pile, 0x4E, static_cast<uint16_t>(kBuildingObjectNumber));
    const TemporaryJump jump(kGetPilePictureAddress, &fillPilePicture);
    FakePilePicture picture{};
    using GetPilePicture = void(__fastcall*)(void*, void*, FakePilePicture*);
    reinterpret_cast<GetPilePicture>(getCallTarget(kGetPilePictureCallAddress))(pile, nullptr, &picture);
    return picture;
}

void __stdcall fillGoodsPicture(FakePilePicture* picture, int, int, int) {
    picture->image = fakePileImage;
    picture->palette = nullptr;
}

// Calls like the building code does, with the pile in both registers that hold it there.
void __declspec(naked) __cdecl callWithPile(void* /*function*/, void* /*pile*/, FakePilePicture* /*picture*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push edi
        mov ebx, [ebp + 12]
        mov edi, ebx
        push 0
        push 1
        push 30
        push dword ptr [ebp + 16]
        call dword ptr [ebp + 8]
        pop edi
        pop ebx
        pop ebp
        ret
    }
}

FakePilePicture getNeededGoodsThroughGame(int playerNumber, uintptr_t callAddress) {
    FakeBuilding building(playerNumber, static_cast<uint16_t>(kSlaughterhouseJob), nullptr);
    building.bytes[0x0A] = 8;
    writeAt(building.bytes, 0x18, kBuildingPosition);
    writeAt(gameImage, kObjectTableAddress + kBuildingObjectNumber * 4, building.bytes);
    uint8_t pile[0x60] = {};
    writeAt(pile, 0x18, kBuildingPosition);
    pile[0x40] = static_cast<uint8_t>(kSheepGood);
    writeAt(pile, 0x4E, static_cast<uint16_t>(kBuildingObjectNumber));
    const TemporaryJump jump(kGetGoodsPictureAddress, &fillGoodsPicture);
    alignas(4) uint8_t buildingPicture[0x400] = {};
    const auto picture = reinterpret_cast<FakePilePicture*>(buildingPicture + kFirstPileInPictureOffset);
    callWithPile(const_cast<void*>(static_cast<const void*>(getCallTarget(callAddress))), pile, picture);
    picture->position = {3, 4};
    placePilesInPicture(buildingPicture);
    return *picture;
}

void testNeededGoods(const RacePack& pack) {
    writeAt(fakePileImage, 10, kFirstSheepPileNumber);
    const auto& pigPicture = pack.findGoodsPicture(kFirstSheepPileNumber)->data;
    for (const uintptr_t callAddress : {kPileInEdiCallAddress, kPileInEbxCallAddress}) {
        const auto pigs = getNeededGoodsThroughGame(2, callAddress);
        check(std::equal(pigPicture.begin(), pigPicture.end(), pigs.image), "player 2 butcher gets pigs");
        check(pigs.position == PicturePosition{96, 24}, "player 2 pigs stand at their own place");
        const auto sheep = getNeededGoodsThroughGame(1, callAddress);
        check(sheep.image == fakePileImage && sheep.position == PicturePosition{3, 4}, "player 1 sheep are unchanged");
    }
}

uint8_t emptyPileImage[14] = {46, 0, 42, 0, 19, 0, 23, 0, 1, 6, 0, 0, 1, 0};
GameObjectPicture pictureOnGround{};

GameObjectPicture* __fastcall fillPictureOnGround(void*, void*) {
    pictureOnGround.mainImage = emptyPileImage;
    pictureOnGround.palette = nullptr;
    return &pictureOnGround;
}

ImageHeader getHeaderOnGroundThroughGame(int playerNumber, int32_t pileTile) {
    FakeBuilding building(playerNumber, static_cast<uint16_t>(kTempleJob), nullptr);
    building.bytes[0x0A] = 8;
    writeAt(building.bytes, 0x18, kBuildingPosition);
    writeAt(gameImage, kObjectTableAddress + kBuildingObjectNumber * 4, building.bytes);
    uint8_t pile[0x60] = {};
    writeAt(pile, 0x18, kBuildingPosition + pileTile);
    pile[0x40] = static_cast<uint8_t>(kWineGood);
    writeAt(pile, 0x4E, static_cast<uint16_t>(kBuildingObjectNumber));
    const TemporaryJump jump(kGetPictureOnGroundAddress, &fillPictureOnGround);
    using GetPicture = GameObjectPicture*(__fastcall*)(void*, void*);
    return readImageHeader(readAt<GetPicture>(gameImage, kPictureOnGroundEntryAddress)(pile, nullptr)->mainImage);
}

void testPilesOnGround() {
    // Four tiles to the left are 96 pixels, and the race wants the beer 58 to the left and 62 below the temple.
    const ImageHeader beer = getHeaderOnGroundThroughGame(2, -4);
    check(beer.left == 19 - (96 - 58) && beer.top == 23 - 62, "player 2 pile on the ground is drawn at its new place");
    const ImageHeader wine = getHeaderOnGroundThroughGame(1, -4);
    check(wine.left == 19 && wine.top == 23, "player 1 pile on the ground stays");
}

void testPilePictures(const RacePack& pack) {
    std::puts("-- piles");
    writeAt(fakePileImage, 10, kFirstWinePileNumber);
    const auto beer = getPilePictureThroughGame(2, kTempleJob, kWineGood, -4);
    const auto& beerPicture = pack.findGoodsPicture(kFirstWinePileNumber)->data;
    check(std::equal(beerPicture.begin(), beerPicture.end(), beer.image), "player 2 wine is drawn as beer");
    check(beer.position == PicturePosition{-58, 62}, "player 2 beer stands between the paws of the sphinx");
    const auto wine = getPilePictureThroughGame(1, kTempleJob, kWineGood, -4);
    check(wine.image == fakePileImage && wine.position == PicturePosition{3, 4}, "player 1 wine is unchanged");
    const auto log = getPilePictureThroughGame(2, kWoodcutterJob, kLogGood, 4);
    check(log.image != nullptr && log.position == PicturePosition{3, 4}, "logs stay where the woodcutter puts them");
    testPilesOnGround();
}

PicturePosition createdPile{};

void __cdecl recordCreatedPile(int x, int y, int) {
    createdPile = {x, y};
}

// The game's function has the building as its first argument and calls with the tile and the good.
__declspec(naked) void __cdecl createPileThroughGame(const void* /*building*/, const void* /*code*/, int /*x*/,
                                                    int /*y*/, int /*good*/) {
    __asm {
        push ebp
        mov ebp, esp
        push dword ptr [ebp + 24]
        push dword ptr [ebp + 20]
        push dword ptr [ebp + 16]
        call dword ptr [ebp + 12]
        mov esp, ebp
        pop ebp
        ret
    }
}

PicturePosition getCreatedPile(int playerNumber, int buildingJob, int good) {
    FakeBuilding building(playerNumber, static_cast<uint16_t>(buildingJob), nullptr);
    writeAt(building.bytes, 0x18, kBuildingPosition);
    const TemporaryJump jump(kCreatePileAddress, &recordCreatedPile);
    createPileThroughGame(building.bytes, getCallTarget(kCreatePileCallAddress), 1, 2, good);
    return createdPile;
}

void testNewPiles() {
    check(getCreatedPile(2, kTempleJob, kWineGood) == PicturePosition{300, 204}, "player 2 beer gets its new tile");
    check(getCreatedPile(2, kWoodcutterJob, kLogGood) == PicturePosition{299, 203}, "player 2 logs get their new tile");
    check(getCreatedPile(2, kTempleJob, kLogGood) == PicturePosition{1, 2}, "other piles keep their tile");
    check(getCreatedPile(1, kTempleJob, kWineGood) == PicturePosition{1, 2}, "player 1 wine keeps its tile");
}

struct FakeConsumer {
    int building;
    int share;
};

struct FakeShareNode {
    uint8_t unused[0x14];
    int share;
};

// Shares of grain by building: a mill, an animal ranch and, once added, the brewery.
constexpr int kGrainBuildings[kShareNodeCount] = {kMillJob, kAnimalRanchJob, kBreweryJob};
FakeShareNode shareNodes[kShareNodeCount];
int consumerCount = 0;
FakeShareNode* foundNode = nullptr;

int __fastcall listFakeConsumers(void*, void*, int, FakeConsumer* consumers) {
    for (int i = 0; i < consumerCount; ++i) {
        consumers[i] = {kGrainBuildings[i], shareNodes[i].share};
    }
    return consumerCount;
}

void __fastcall findFakeBuilding(void*, void*, FakeShareNode** node, const int* building) {
    const auto place = std::find(std::begin(kGrainBuildings), std::end(kGrainBuildings), *building);
    const int index = static_cast<int>(place - std::begin(kGrainBuildings));
    consumerCount = std::max(consumerCount, index + 1);
    foundNode = &shareNodes[index];
    *node = foundNode;
}

void __fastcall findFakeGood(void*, void*, FakeShareNode** node, const int*) {
    *node = foundNode;
}

int listConsumersThroughGame(int playerNumber, FakeConsumer* consumers) {
    uint8_t sector[0x300] = {};
    sector[0x12] = static_cast<uint8_t>(playerNumber);
    const TemporaryJump listJump(kListConsumersAddress, &listFakeConsumers);
    const TemporaryJump buildingJump(kFindOrAddBuildingAddress, &findFakeBuilding);
    const TemporaryJump goodJump(kFindOrAddGoodAddress, &findFakeGood);
    using ListConsumers = int(__fastcall*)(void*, void*, int, FakeConsumer*);
    return reinterpret_cast<ListConsumers>(getCallTarget(kListConsumersCallAddress))(sector + 0x218, nullptr,
                                                                                    kGrainGood, consumers);
}

void testGoodsShares() {
    std::puts("-- shares of goods");
    consumerCount = 2;
    shareNodes[0].share = 60;
    shareNodes[1].share = 40;
    FakeConsumer consumers[5] = {};
    check(listConsumersThroughGame(1, consumers) == 2 && consumers[0].share == 60, "player 1 shares are unchanged");
    check(listConsumersThroughGame(2, consumers) == 3 && consumers[0].share == 45 && consumers[1].share == 30 &&
              consumers[2].building == kBreweryJob && consumers[2].share == 25,
          "the brewery gets a quarter of the grain");
    shareNodes[2].share = 70;
    check(listConsumersThroughGame(2, consumers) == 3 && consumers[0].share == 45 && consumers[2].share == 70,
          "shares that the player has changed stay");
}

constexpr uintptr_t kFightAddress = 0x198610;
constexpr uintptr_t kFightWhileMarchingAddress = 0x198A70;
constexpr uintptr_t kMedicRulesAddress = 0xDCE1F4;
constexpr uintptr_t kFindDistantMedicTargetAddress = 0x199650;
constexpr uintptr_t kIsMedicTargetValidAddress = 0x198570;
constexpr uintptr_t kAttackVtableEntryAddress = 0xC5C3A0;
constexpr uintptr_t kAttackAddress = 0x18A750;
constexpr uintptr_t kTeamByPlayerAddress = 0xEDCD0C;
constexpr uintptr_t kEnemiesByPlayerAddress = 0xEDCD54;
constexpr uintptr_t kManagersPointerAddress = 0x10540D0;
constexpr uintptr_t kProjectileKindsAddress = 0xC00640;
constexpr int kProjectileKindSize = 28;
constexpr size_t kChooseDirectionOffset = 20;
// Returns direction 0 for every flight; the sun has pictures for no other one.
constexpr uintptr_t kOnlyDirectionAddress = 0xE1F20;
constexpr uintptr_t kSettlersByMapBlockAddress = 0x102F294;
constexpr size_t kMapBlockSize = 16;
constexpr size_t kMapBlocksPerRow = 64;
constexpr size_t kMapBlockEntrySize = 20;
constexpr uint16_t kMedicType = 35;
constexpr uint16_t kMedicNumber = 20;
constexpr uint16_t kTargetNumber = 21;
constexpr uint32_t kFightableSwordsman = 0x2030102;
constexpr uint32_t kNextDecisionTime = 100;
constexpr int kArrivalDelay = 25;
constexpr int kSunPicture = 10;
constexpr int kHitPicture = 51;
constexpr int kHealPicture = 53;

int attackedTarget = 0;
int shotPicture = 0;
const uint8_t* shotDirectionFunction = nullptr;
std::vector<std::pair<int, int>> shownEffects;

int __fastcall answerNothing(void*, void*) {
    return 0;
}

int __fastcall takeNextStep(void*, void*, void*) {
    return 0;
}

void __fastcall recordAttack(void*, void*, void*, int target, int) {
    attackedTarget = target;
}

int __fastcall findNoDistantTarget(void*, void*, void*, void*) {
    return 0;
}

int __fastcall acceptTarget(void*, void*, void*, int) {
    return 1;
}

int __fastcall recordEffect(void*, void*, int picture, int, int, int, int delay, int, int) {
    shownEffects.emplace_back(picture, delay);
    return delay;
}

int __fastcall recordProjectile(void*, void*, int kind, int32_t, int32_t, int, int, int) {
    shotPicture = readAt<int>(gameImage + kProjectileKindsAddress + kind * kProjectileKindSize, 0);
    shotDirectionFunction = readAt<const uint8_t*>(gameImage + kProjectileKindsAddress + kind * kProjectileKindSize,
                                                   kChooseDirectionOffset);
    return kArrivalDelay;
}

struct FakeBehaviour {
    void** vtable;
    void* rules;
    uint8_t state = 0;
    uint8_t flags = 0;
    uint16_t target = 0;
    int32_t destination = 0;
    uint32_t order = 0;
    uint32_t nextDecisionTime = 0;
};

// A medic and one other soldier on an otherwise empty map.
struct BattleScene {
    std::vector<uint16_t> objectMap = std::vector<uint16_t>(kTestMapSize * kTestMapSize);
    FakeBuilding medic;
    FakeBuilding target;
    void* movementVtable[12] = {};
    void* movement = movementVtable;
    void* behaviourVtable[5] = {};
    FakeBehaviour behaviour{behaviourVtable, gameImage + kMedicRulesAddress};

    BattleScene(int playerNumber, int targetPlayerNumber, int distance)
        : medic(playerNumber, kMedicType, nullptr), target(targetPlayerNumber, 29, nullptr) {
        std::fill(std::begin(movementVtable), std::end(movementVtable), reinterpret_cast<void*>(&answerNothing));
        std::fill(std::begin(behaviourVtable), std::end(behaviourVtable), reinterpret_cast<void*>(&takeNextStep));
        behaviourVtable[3] = reinterpret_cast<void*>(&recordAttack);
        writeAt(gameImage, kMapSizeAddress, kTestMapSize);
        writeAt(gameImage, kObjectMapAddress, objectMap.data());
        for (int player = 1; player <= 2; ++player) {
            writeAt(gameImage, kTeamByPlayerAddress + player * 4, player);
            writeAt(gameImage, kEnemiesByPlayerAddress + player * 4, player == 1 ? 2 : 1);
        }
        place(kMedicNumber, medic, kTestTile);
        place(kTargetNumber, target, kTestTile + distance);
        writeAt<void*>(medic.bytes, 0x4C, &movement);
        attackedTarget = 0;
    }

    void place(uint16_t objectNumber, FakeBuilding& soldier, int tileX) {
        soldier.bytes[0x0A] = 1;
        writeAt(soldier.bytes, 0x14, kFightableSwordsman);
        writeAt(soldier.bytes, 0x18, (kTestTile << 16) + tileX);
        writeAt(gameImage, kObjectTableAddress + objectNumber * 4, soldier.bytes);
        objectMap[kTestTile * kTestMapSize + tileX] = objectNumber;
    }

    void decide(uintptr_t fightAddress, uint32_t time) {
        const TemporaryJump distantTargetJump(kFindDistantMedicTargetAddress, &findNoDistantTarget);
        reinterpret_cast<void(__fastcall*)(void*, void*, void*, uint32_t, uint32_t)>(gameImage + fightAddress)(
            &behaviour, nullptr, medic.bytes, time, 0);
    }
};

int getAttackedTarget(int playerNumber, int distance) {
    BattleScene scene(playerNumber, playerNumber == 1 ? 2 : 1, distance);
    scene.decide(kFightAddress, kNextDecisionTime);
    check(scene.behaviour.rules == gameImage + kMedicRulesAddress, "saves see the medic's own rules");
    return attackedTarget;
}

// The medic has already chosen the wounded soldier and is on the way to him.
int getHealedSoldier(int playerNumber, int distance) {
    BattleScene scene(playerNumber, playerNumber, distance);
    const TemporaryJump woundedJump(kIsMedicTargetValidAddress, &acceptTarget);
    scene.behaviour.target = kTargetNumber;
    scene.behaviour.nextDecisionTime = kNextDecisionTime;
    scene.decide(kFightAddress, kNextDecisionTime - 1);
    return attackedTarget;
}

void castSpell(int playerNumber, int targetPlayerNumber) {
    BattleScene scene(playerNumber, targetPlayerNumber, 2);
    void* effectsVtable[7] = {};
    effectsVtable[4] = reinterpret_cast<void*>(&recordEffect);
    effectsVtable[6] = reinterpret_cast<void*>(&recordProjectile);
    void* effects = effectsVtable;
    uint8_t managers[0x28] = {};
    writeAt<void*>(managers, 0x24, &effects);
    writeAt<void*>(gameImage, kManagersPointerAddress, managers);
    shownEffects.clear();
    shotPicture = 0;
    const TemporaryJump attackJump(kAttackAddress, &recordAttack);
    readAt<void(__fastcall*)(void*, void*, void*, int, int)>(gameImage, kAttackVtableEntryAddress)(
        &scene.behaviour, nullptr, scene.medic.bytes, kTargetNumber, 1);
    check(attackedTarget == kTargetNumber, "the game's own attack runs");
}

void testSpells() {
    std::puts("-- spells of the medics");
    check(getAttackedTarget(2, 5) == kTargetNumber, "player 2 medic attacks an enemy five tiles away");
    check(getAttackedTarget(2, 1) == kTargetNumber, "player 2 medic attacks an enemy beside him");
    check(getAttackedTarget(2, 9) == 0, "player 2 medic can't reach an enemy nine tiles away");
    check(getAttackedTarget(1, 5) == 0, "player 1 medic has to walk to an enemy");
    check(getHealedSoldier(2, 5) == 0, "player 2 medic doesn't heal from a distance");
    check(getHealedSoldier(2, 2) == kTargetNumber, "player 2 medic heals a soldier next to him");
    check(getHealedSoldier(1, 5) == kTargetNumber, "player 1 medic heals as before");
    BattleScene marching(2, 1, 5);
    const size_t mapBlock = kTestTile / kMapBlockSize * (kMapBlocksPerRow + 1);
    writeAt(gameImage, kSettlersByMapBlockAddress + mapBlock * kMapBlockEntrySize, kTargetNumber);
    marching.decide(kFightWhileMarchingAddress, kNextDecisionTime);
    check(attackedTarget == kTargetNumber, "player 2 medic attacks while marching");
    castSpell(2, 1);
    check(shotPicture == kSunPicture && shownEffects == std::vector<std::pair<int, int>>{{kHitPicture, kArrivalDelay}},
          "a sun disc flies to the enemy");
    check(shotDirectionFunction == gameImage + kOnlyDirectionAddress, "the sun disc looks the same in every direction");
    castSpell(2, 2);
    check(shotPicture == 0 && shownEffects.size() == 1 && shownEffects[0].first == kHealPicture,
          "healing shows no sun disc");
    castSpell(1, 2);
    check(shotPicture == 0 && shownEffects.empty(), "player 1 medic casts nothing");
}

constexpr uintptr_t kCastPriestSpellAddress = 0xF5C50;
constexpr uintptr_t kPlayerCountAddress = 0xE94828;
constexpr uintptr_t kPlayerRacesAddress = 0x109B5D4;
constexpr size_t kPlayerRaceSize = 60;
// Radius, smallest and largest number of targets, duration, picture and sound: a table for every race each.
constexpr uintptr_t kSpellTablesAddresses[] = {0xC00900, 0xC008EC, 0xBFFF44, 0xBFFB4C, 0xC0091C, 0xC008D8};
constexpr int kFirstUniqueSlot = 4;
constexpr int kRomanSpellValue = 9;
constexpr int kCastX = 30;
constexpr int kCastY = 40;

struct RecordedCast {
    uintptr_t function;
    int x;
    int y;
    int radius;
    int limit;
    int duration;
    int soldierPicture;
};

RecordedCast recordedCast{};

// The place of the instruction with the picture for the soldiers, or 0 for a spell without one.
template <uintptr_t functionAddress, uintptr_t pictureAddress>
int __fastcall recordPriestSpell(const int* cast) {
    recordedCast = {functionAddress, cast[2], cast[3], cast[4], cast[5], cast[6],
                    pictureAddress == 0 ? 0 : gameImage[pictureAddress + 1]};
    return 1;
}

constexpr uintptr_t kShieldAddress = 0xF3D00;
constexpr uintptr_t kLightningAddress = 0xF3D20;
constexpr uintptr_t kConvertAddress = 0xF3E60;
constexpr uintptr_t kReplenishAddress = 0xF3FD0;
constexpr uintptr_t kFreezeAddress = 0xF42E0;
constexpr uintptr_t kGrowthAddress = 0xF4450;
// Shield and freeze share this function; the flag tells what happens to the soldiers.
constexpr uintptr_t kChangeSoldiersAddress = 0xF34F0;
constexpr uint32_t kShieldFlag = 0x200000;
constexpr uintptr_t kLightningPictureAddress = 0xF3E20;

int __fastcall recordChangedSoldiers(const int* cast, void*, uint32_t, int, uint32_t flag, int picture, const int*) {
    recordedCast = {flag == kShieldFlag ? kShieldAddress : kFreezeAddress, cast[2], cast[3], cast[4], cast[5], cast[6],
                    picture};
    return 1;
}

// The function takes two arguments in registers, but leaves the third one on the stack.
void __declspec(naked) __cdecl callCastPriestSpell(void* /*function*/, int /*caster*/, int /*spell*/, int /*place*/) {
    __asm {
        push ebp
        mov ebp, esp
        push dword ptr [ebp + 20]
        mov ecx, [ebp + 12]
        mov edx, [ebp + 16]
        call dword ptr [ebp + 8]
        mov esp, ebp
        pop ebp
        ret
    }
}

void castPriestSpell(int playerNumber, int slot) {
    void* effectsVtable[7] = {};
    effectsVtable[4] = reinterpret_cast<void*>(&recordEffect);
    void* effects = effectsVtable;
    uint8_t managers[0x28] = {};
    writeAt<void*>(managers, 0x24, &effects);
    writeAt<void*>(gameImage, kManagersPointerAddress, managers);
    writeAt(gameImage, kPlayerCountAddress, 2);
    writeAt(gameImage, kPlayerRacesAddress + playerNumber * kPlayerRaceSize, 0);
    shownEffects.clear();
    recordedCast = {};
    const TemporaryJump changeSoldiers(kChangeSoldiersAddress, &recordChangedSoldiers);
    const TemporaryJump lightning(kLightningAddress, &recordPriestSpell<kLightningAddress, kLightningPictureAddress>);
    const TemporaryJump convert(kConvertAddress, &recordPriestSpell<kConvertAddress, 0>);
    const TemporaryJump replenish(kReplenishAddress, &recordPriestSpell<kReplenishAddress, 0>);
    const TemporaryJump growth(kGrowthAddress, &recordPriestSpell<kGrowthAddress, 0>);
    callCastPriestSpell(gameImage + kCastPriestSpellAddress, 0, (kCastX << 16) + (slot << 8) + playerNumber, kCastY);
}

void setRomanSpellValues() {
    for (const uintptr_t tables : kSpellTablesAddresses) {
        const auto table = readAt<uint8_t*>(gameImage, tables);
        for (int slot = 0; slot < 8; ++slot) {
            writeAt(table, 8 + slot * 4, kRomanSpellValue);
        }
    }
}

constexpr uintptr_t kPlantVtableAddress = 0xC59F44;
constexpr uintptr_t kGrowAddress = 0x1664F0;
constexpr uintptr_t kWaitAddress = 0x16D5D0;
constexpr uintptr_t kFieldIsRipeAddress = 0x164390;
constexpr uintptr_t kGameDataPointerAddress = 0xE94814;
constexpr int kGrainNumber = 21;
constexpr int kGrainType = 209;
constexpr int kRipeStage = 3;

// Puts back a value of the game when the object is destroyed, because the following tests need it.
class SavedGameValue {
public:
    explicit SavedGameValue(uintptr_t address) : address_(address), value_(readAt<uint32_t>(gameImage, address)) {}
    SavedGameValue(const SavedGameValue&) = delete;
    SavedGameValue& operator=(const SavedGameValue&) = delete;
    ~SavedGameValue() { writeAt(gameImage, address_, value_); }

private:
    uintptr_t address_;
    uint32_t value_;
};

void __stdcall skipWaiting(int, int) {}
void __stdcall skipRipeField(int, int, int, int) {}

// The growth stage of a field after the flood and one step of the game's own growing.
int getStageAfterFlood(int playerNumber, int distance) {
    const SavedGameValue savedGameData(kGameDataPointerAddress);
    alignas(4) uint8_t field[0x50] = {};
    std::vector<uint8_t> pictures(kGrainType * 4 + 0x20);
    std::vector<uint8_t> gameData(0x780);
    writeAt<void*>(gameData.data(), 0x764, pictures.data());
    writeAt<void*>(gameImage, kGameDataPointerAddress, gameData.data());
    writeAt<void*>(field, 0, gameImage + kPlantVtableAddress);
    writeAt<uint16_t>(field, 0x0C, kGrainType);
    writeAt<uint32_t>(field, 0x14, 0x20100100);
    writeAt<uint32_t>(field, 0x18, (kCastY << 16) + kCastX + distance);
    writeAt<void*>(gameImage, kObjectTableAddress + kGrainNumber * 4, field);
    castPriestSpell(playerNumber, kFirstUniqueSlot + 3);
    const TemporaryJump waiting(kWaitAddress, &skipWaiting);
    const TemporaryJump ripe(kFieldIsRipeAddress, &skipRipeField);
    reinterpret_cast<void(__fastcall*)(void*)>(gameImage + kGrowAddress)(field);
    writeAt<void*>(gameImage, kObjectTableAddress + kGrainNumber * 4, nullptr);
    return field[0x45];
}

constexpr uintptr_t kGroundMapAddress = 0x11630D4;
constexpr uintptr_t kTakenMapAddress = 0x11630D8;
constexpr uintptr_t kPlantMapAddress = 0x11630E0;
constexpr uintptr_t kCreateObjectAddress = 0x163940;
constexpr uintptr_t kMarkGroundAddress = 0x163510;
constexpr uint8_t kGrass = 0x10;
constexpr uint8_t kDesert = 0x40;

std::vector<std::pair<int, int>> ripeFields;
std::vector<uint8_t> takenMap;

int __stdcall recordCreatedField(int x, int y, int type, int, int isRipe, int number, void*) {
    if (type == kGrainType && isRipe == 1 && number == 0) {
        ripeFields.emplace_back(x, y);
    }
    return 1;
}

void __stdcall takeGround(int x, int y, int, int) {
    for (const auto& [stepX, stepY] : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 1}, {-1, 0}, {-1, -1}, {0, -1}}) {
        takenMap[(y + stepY) * kTestMapSize + x + stepX] = 0x42;
    }
}

// Casts the flood on ground of one type; the game's own code decides where a farmer could sow.
void floodGround(int playerNumber, uint8_t groundType, bool isTaken) {
    std::vector<uint8_t> ground(kTestMapSize * kTestMapSize * 4);
    for (size_t i = 1; i < ground.size(); i += 4) {
        ground[i] = groundType;
    }
    std::vector<uint16_t> objects(kTestMapSize * kTestMapSize);
    takenMap.assign(kTestMapSize * kTestMapSize, isTaken ? uint8_t{1} : uint8_t{0});
    writeAt(gameImage, kMapSizeAddress, kTestMapSize);
    writeAt(gameImage, kGroundMapAddress, ground.data());
    writeAt(gameImage, kTakenMapAddress, takenMap.data());
    writeAt(gameImage, kPlantMapAddress, objects.data());
    ripeFields.clear();
    const TemporaryJump create(kCreateObjectAddress, &recordCreatedField);
    const TemporaryJump mark(kMarkGroundAddress, &takeGround);
    castPriestSpell(playerNumber, kFirstUniqueSlot + 3);
}

bool hasShownPicture(int picture) {
    return shownEffects.size() == 1 && shownEffects[0].first == picture;
}

void testPriestSpells() {
    std::puts("-- spells of the priests");
    const SavedGameValue savedMapSize(kMapSizeAddress);
    const SavedGameValue savedGround(kGroundMapAddress);
    const SavedGameValue savedTakenMap(kTakenMapAddress);
    const SavedGameValue savedPlantMap(kPlantMapAddress);
    // A map without grass, so that only the tests with grass let grain appear.
    std::vector<uint8_t> bareGround(kTestMapSize * kTestMapSize * 4);
    std::vector<uint16_t> noObjects(kTestMapSize * kTestMapSize);
    writeAt(gameImage, kGroundMapAddress, bareGround.data());
    writeAt(gameImage, kPlantMapAddress, noObjects.data());
    writeAt(gameImage, kMapSizeAddress, kTestMapSize);
    setRomanSpellValues();
    const uintptr_t egyptianFunctions[] = {kShieldAddress, kLightningAddress, kFreezeAddress, kGrowthAddress};
    const uintptr_t romanFunctions[] = {kShieldAddress, kLightningAddress, kConvertAddress, kReplenishAddress};
    const int radii[] = {8, 8, 10, 10};
    const int seconds[] = {15, 20, 15, 20};
    const int pictures[] = {39, 4, 36, 37};
    const int soldierPictures[] = {54, 34, 36, 0};
    const int romanSoldierPictures[] = {54, 54, 0, 0};
    for (int i = 0; i < 4; ++i) {
        castPriestSpell(2, kFirstUniqueSlot + i);
        check(recordedCast.function == egyptianFunctions[i] && recordedCast.radius == radii[i] &&
                  recordedCast.duration == seconds[i] * 14,
              "player 2 priest casts an Egyptian spell");
        check(recordedCast.x == kCastX && recordedCast.y == kCastY, "the spell hits the chosen place");
        check(hasShownPicture(pictures[i]) && recordedCast.soldierPicture == soldierPictures[i],
              "the Egyptian spell has its own pictures");
        castPriestSpell(1, kFirstUniqueSlot + i);
        check(recordedCast.function == romanFunctions[i] && recordedCast.radius == kRomanSpellValue &&
                  hasShownPicture(kRomanSpellValue) && recordedCast.soldierPicture == romanSoldierPictures[i],
              "player 1 priest casts the Roman spell");
    }
    floodGround(2, kGrass, false);
    check(ripeFields.size() == 15 && ripeFields.front() == std::pair{kCastX, kCastY},
          "the flood lets ripe grain appear on grass");
    check(std::set<std::pair<int, int>>(ripeFields.begin(), ripeFields.end()).size() == ripeFields.size(),
          "every field has its own place");
    floodGround(2, kDesert, false);
    check(ripeFields.empty(), "no grain appears in the desert");
    floodGround(2, kGrass, true);
    check(ripeFields.empty(), "no grain appears on taken ground");
    floodGround(1, kGrass, false);
    check(ripeFields.empty(), "a Roman spell lets no grain appear");
    writeAt(gameImage, kGroundMapAddress, bareGround.data());
    writeAt(gameImage, kPlantMapAddress, noObjects.data());
    check(getStageAfterFlood(2, 5) == kRipeStage, "the flood makes grain ripe at once");
    check(getStageAfterFlood(2, 11) == 0, "grain far away keeps growing slowly");
    check(getStageAfterFlood(1, 5) == 0, "a Roman spell doesn't change the grain");
}

constexpr uintptr_t kBuildingTableAddress = 0x109C600;
constexpr size_t kBuildingRecordSize = 0x32C;
constexpr uintptr_t kDemolishAddress = 0x140200;
constexpr uintptr_t kDropGoodsAddress = 0x170C60;
constexpr uintptr_t kPrepareLoadedSiteAddress = 0x1419C0;
constexpr uintptr_t kCountCostsAddress = 0xF8730;
constexpr uintptr_t kUpdateStatisticsAddress = 0xF8450;
constexpr uintptr_t kPlayerStatisticsAddress = 0xDABE34;
constexpr size_t kPlayerStatisticsSize = 0x1128;
constexpr uintptr_t kFindTreePlaceEntryAddress = 0xD64FD0;
constexpr uintptr_t kForesterTickEntryAddress = 0xC58E0C;
constexpr uintptr_t kForesterTickAddress = 0x14EF60;
constexpr uintptr_t kFindTreePlaceAddress = 0x14E1C0;
constexpr uintptr_t kFindMayanTreePlaceAddress = 0x14E260;
constexpr uintptr_t kChooseTreeCallAddress = 0x14F061;
constexpr uintptr_t kChooseTreeAddress = 0x1637D0;

std::vector<int> droppedGoods;
int treePlaceRace = 0;
int treeRace = 0;

void __stdcall recordDroppedGoods(int, int, int, int amount) {
    droppedGoods.push_back(amount);
}

void __stdcall ignoreStatistics(int) {}

int __cdecl findPlaceOnGrass(int, int, int) {
    treePlaceRace = 0;
    return 0;
}

int __cdecl findPlaceOnDesert(int, int, int) {
    treePlaceRace = 2;
    return 0;
}

int __stdcall recordTreeRace(int, int race, int) {
    treeRace = race;
    return 0;
}

void __fastcall searchAndPlant(void*, void*, void*) {
    readAt<int(__cdecl*)(int, int, int)>(gameImage, kFindTreePlaceEntryAddress)(0, 0, 0);
    reinterpret_cast<int(__stdcall*)(int, int, int)>(getCallTarget(kChooseTreeCallAddress))(2, 0, 0x10);
}

void setCastlePrice(uint8_t stone, uint8_t boards) {
    uint8_t* record = gameImage + kBuildingTableAddress + kCastleJob * kBuildingRecordSize;
    record[2] = stone;
    record[3] = boards;
}

// Demolishing gives back half of the price: first the boards, then the stone.
std::vector<int> getRefund(int playerNumber) {
    const TemporaryJump dropJump(kDropGoodsAddress, &recordDroppedGoods);
    FakeBuilding castle(playerNumber, kCastleJob, nullptr);
    castle.bytes[0x40] = kCastleJob;
    droppedGoods.clear();
    reinterpret_cast<void(__stdcall*)(void*)>(gameImage + kDemolishAddress)(castle.bytes);
    return droppedGoods;
}

std::pair<int, int> getSitePrice(int playerNumber) {
    FakeBuilding castle(playerNumber, kCastleJob, nullptr);
    castle.bytes[0x40] = kCastleJob;
    uint8_t site[0x200] = {};
    reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(gameImage + kPrepareLoadedSiteAddress)(site, nullptr,
                                                                                                    castle.bytes);
    return {site[0x195], site[0x193]};
}

std::pair<int, int> getCountedPrice(int playerNumber) {
    const TemporaryJump updateJump(kUpdateStatisticsAddress, &ignoreStatistics);
    uint8_t* statistics = gameImage + kPlayerStatisticsAddress + playerNumber * kPlayerStatisticsSize;
    writeAt(statistics, 0xBA4, 0);
    writeAt(statistics, 0xBA8, 0);
    reinterpret_cast<void(__stdcall*)(int, int, int, int)>(gameImage + kCountCostsAddress)(playerNumber, 0,
                                                                                           kCastleJob, 1);
    return {readAt<int>(statistics, 0xBA8), readAt<int>(statistics, 0xBA4)};
}

void testPrices() {
    std::puts("-- prices of buildings");
    setCastlePrice(12, 8);
    check(getRefund(1) == std::vector<int>{4, 6}, "player 1 gets half of the Roman price back");
    check(getRefund(2) == std::vector<int>{3, 7}, "player 2 gets half of the Egyptian price back");
    check(getSitePrice(1) == std::pair(12, 8), "player 1 building site needs the Roman price");
    check(getSitePrice(2) == std::pair(14, 6), "player 2 building site needs the Egyptian price");
    check(getCountedPrice(1) == std::pair(12, 8), "statistics count the Roman price");
    check(getCountedPrice(2) == std::pair(14, 6), "statistics count the Egyptian price");
}

int getTreePlaceRace(int playerNumber) {
    const TemporaryJump tickJump(kForesterTickAddress, &searchAndPlant);
    const TemporaryJump grassJump(kFindTreePlaceAddress, &findPlaceOnGrass);
    const TemporaryJump desertJump(kFindMayanTreePlaceAddress, &findPlaceOnDesert);
    const TemporaryJump treeJump(kChooseTreeAddress, &recordTreeRace);
    FakeBuilding forester(playerNumber, 2, nullptr);
    readAt<void(__fastcall*)(void*, void*, void*)>(gameImage, kForesterTickEntryAddress)(nullptr, nullptr,
                                                                                         forester.bytes);
    return treePlaceRace;
}

void testForester() {
    std::puts("-- trees");
    check(getTreePlaceRace(1) == 0 && treeRace == 0, "player 1 forester plants Roman trees on grass");
    check(getTreePlaceRace(2) == 2 && treeRace == 2, "player 2 forester plants palms, on desert too");
}

constexpr uintptr_t kTowerShotAddress = 0x18C200;
constexpr uintptr_t kReduceDamageAddress = 0x180020;
constexpr uintptr_t kSpecialStrikeAddress = 0x17FD80;
constexpr uintptr_t kGameTimePointerAddress = 0xE938AC;
constexpr uintptr_t kRandomStatePointerAddress = 0x10540C8;
constexpr uintptr_t kHitChanceAddress = 0xDCDB80;
constexpr uintptr_t kFinishStrikeAddress = 0x186930;
constexpr uint16_t kBowmanType = 32;
constexpr uint16_t kSwordsmanType = 29;
constexpr uint16_t kSquadLeaderType = 44;
constexpr uint16_t kBlowgunWarriorType = 41;
constexpr uint8_t kStrikingState = 0x10;

int receivedDamage = 0;
uint32_t shotTime = 0;

void __stdcall finishStrike(void*) {}

// Asks the victim's role how much of the damage it suffers, like the game's settlers do.
void __fastcall receiveDamage(void* victim, void*, int damage, int) {
    receivedDamage = reinterpret_cast<int(__fastcall*)(void*, void*, int)>(gameImage + kReduceDamageAddress)(
        readAt<void*>(victim, 0x58), nullptr, damage);
}

int getReceivedDamage(int attackingPlayer, uint16_t attackerType, uint16_t victimType, uint8_t strength) {
    const TemporaryJump finishJump(kFinishStrikeAddress, &finishStrike);
    FakeBuilding attacker(attackingPlayer, attackerType, nullptr);
    FakeBuilding victim(3 - attackingPlayer, victimType, nullptr);
    void* victimVtable[8] = {};
    victimVtable[7] = reinterpret_cast<void*>(&receiveDamage);
    uint8_t victimRole[0x40] = {};
    writeAt<uint16_t>(victimRole, 0x12, kTargetNumber);
    writeAt<void*>(victim.bytes, 0, victimVtable);
    writeAt<uint32_t>(victim.bytes, 0x14, 0x2030000);
    writeAt<void*>(victim.bytes, 0x58, victimRole);
    writeAt<void*>(gameImage, kObjectTableAddress + kTargetNumber * 4, victim.bytes);
    uint8_t weapon[8] = {0, 0, 0, strength};
    uint8_t attackerRole[0x80] = {};
    attackerRole[4] = kStrikingState;
    writeAt<uint16_t>(attackerRole, 0x22, kTargetNumber);
    writeAt<void*>(attackerRole, 0x5C, weapon);
    writeAt<uint32_t>(attackerRole, 0x60, shotTime + 1);
    uint32_t gameTime[16] = {shotTime};
    uint8_t randomState[0x80] = {};
    writeAt<void*>(gameImage, kGameTimePointerAddress, gameTime);
    writeAt<void*>(gameImage, kRandomStatePointerAddress, randomState);
    writeAt<uint32_t>(gameImage, kHitChanceAddress, 0x10000);
    setLocalPlayer(5);
    receivedDamage = 0;
    reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(gameImage + kSpecialStrikeAddress)(attackerRole, nullptr,
                                                                                                attacker.bytes);
    return receivedDamage;
}

// Lets many soldiers be shot down with equal hits and returns which part of the damage they suffered.
double getSufferedPart(int damage) {
    constexpr uint32_t kSoldierCount = 500;
    constexpr uint32_t kTimeBetweenHits = 30;
    constexpr int kFullHealth = 200;
    int hitCount = 0;
    int lostHealth = 0;
    for (uint32_t soldier = 1; soldier <= kSoldierCount; ++soldier) {
        int health = kFullHealth;
        uint32_t gameTime = soldier * 1000;
        while (health > damage) {
            const int loss = removeThird(damage, gameTime);
            health -= loss;
            lostHealth += loss;
            gameTime += kTimeBetweenHits;
            ++hitCount;
        }
    }
    return static_cast<double>(lostHealth) / (hitCount * damage);
}

// Arrows cost squad leaders a single point, so some must be blocked and others not, although their health stays the same.
bool isSmallestHitSometimesBlocked() {
    constexpr int kShotCount = 60;
    int lostHealth = 0;
    for (int shot = 1; shot <= kShotCount; ++shot) {
        shotTime = static_cast<uint32_t>(shot);
        lostHealth += getReceivedDamage(1, kBowmanType, kSquadLeaderType, 1);
    }
    shotTime = 0;
    std::printf("      %d of %d smallest hits hurt\n", lostHealth, kShotCount);
    return lostHealth > kShotCount / 2 && lostHealth < kShotCount * 5 / 6;
}

void testFairRounding() {
    constexpr double kTwoThirds = 2.0 / 3.0;
    constexpr double kTolerance = 0.01;
    bool isFair = true;
    for (int damage = 1; damage <= 20; ++damage) {
        isFair = isFair && std::abs(getSufferedPart(damage) - kTwoThirds) < kTolerance;
    }
    check(isFair, "small hits lose exactly a third on average too");
    check(isSmallestHitSometimesBlocked() == kAreSwordsmenShielded, "smallest hits are only blocked by shields");
}

void testShields() {
    constexpr int kShieldedDamage = kAreSwordsmenShielded ? 8 : 12;
    std::puts(kAreSwordsmenShielded ? "-- distant attacks" : "-- distant attacks (shields are off: full damage expected)");
    check(getReceivedDamage(1, kBowmanType, kSwordsmanType, 12) == kShieldedDamage, "arrows hurt swordsmen as the shield rule says");
    check(getReceivedDamage(2, kBowmanType, kSquadLeaderType, 12) == kShieldedDamage, "arrows hurt squad leaders as the shield rule says");
    check(getReceivedDamage(1, kBlowgunWarriorType, kSwordsmanType, 12) == kShieldedDamage, "darts hurt swordsmen as the shield rule says");
    check(getReceivedDamage(1, kBowmanType, kBowmanType, 12) == 12, "arrows hurt bowmen as before");
    check(getReceivedDamage(1, kSwordsmanType, kSwordsmanType, 12) == 12, "swords hurt swordsmen as before");
    check(getReceivedDamage(1, kMedicType, kSwordsmanType, 12) == 12, "Roman medics fight side by side");
    check(getReceivedDamage(2, kMedicType, kSwordsmanType, 12) == kShieldedDamage, "Egyptian medics attack from a distance");
    testFairRounding();
}

constexpr uintptr_t kManTowersEntryAddress = 0xC2B2E8;
constexpr uintptr_t kManTowersAddress = 0x32930;
constexpr uintptr_t kSendOrderAddress = 0x1A7990;
constexpr uintptr_t kTryBuildingSiteAddress = 0x13E4E0;
constexpr uintptr_t kSiteRoleVtableAddress = 0xC591BC;
constexpr size_t kObjectTableSize = 0x10000 * sizeof(void*);
constexpr int kBuildOrder = 0x13A1;
constexpr int kFillTowerOrder = 0x13A7;
constexpr int kValidSiteColumn = 105;
constexpr int kValidSiteRow = 103;

struct Order {
    int number;
    int firstValue;
    int secondValue;
    int playerNumber;

    bool operator==(const Order&) const = default;
};

std::vector<Order> sentOrders;

void __stdcall recordOrder(int number, int firstValue, int secondValue, int playerNumber) {
    sentOrders.push_back({number, firstValue, secondValue, playerNumber});
}

int __stdcall allowOneSite(int x, int y, int, int, int) {
    return x == kValidSiteColumn && y == kValidSiteRow ? 1 : 0;
}

uint32_t __fastcall manNoTowers(void*, void*, uint32_t, uint32_t) {
    return 0;
}

// A computer player with an army and an outpost, and an enemy outpost.
class DefenceScene {
public:
    DefenceScene() {
        std::memset(gameImage + kObjectTableAddress, 0, kObjectTableSize);
        for (int player = 1; player <= 2; ++player) {
            writeAt(gameImage, kTeamByPlayerAddress + player * 4, player);
        }
        addBuilding(1, 46, 100, 100, kTowerRoleVtableAddress);
        addBuilding(2, 46, 300, 300, kTowerRoleVtableAddress);
        info_[0xDD] = 3;
        info_[0xDE] = 3;
    }
    DefenceScene(const DefenceScene&) = delete;
    DefenceScene& operator=(const DefenceScene&) = delete;
    ~DefenceScene() { std::memset(gameImage + kObjectTableAddress, 0, kObjectTableSize); }

    int addBuilding(int playerNumber, uint8_t type, int x, int y, uintptr_t roleVtableAddress) {
        auto& role = *roles_.emplace_back(std::make_unique<std::array<uint8_t, 0x200>>());
        writeAt<void*>(role.data(), 0, gameImage + roleVtableAddress);
        writeAt<void*>(role.data(), 0x178, info_);
        auto& building = *objects_.emplace_back(std::make_unique<FakeBuilding>(playerNumber, type, role.data()));
        building.bytes[0x0A] = 8;
        return addObject(building, x, y);
    }

    void addSoldiers(int playerNumber, int count) {
        for (int i = 0; i < count; ++i) {
            auto& soldier = *objects_.emplace_back(std::make_unique<FakeBuilding>(playerNumber, kBowmanType, nullptr));
            soldier.bytes[0x0A] = 1;
            addObject(soldier, 90, 90);
        }
    }

    std::vector<Order> plan(uint32_t time, int localPlayer = 2) const {
        const TemporaryJump orderJump(kSendOrderAddress, &recordOrder);
        const TemporaryJump siteJump(kTryBuildingSiteAddress, &allowOneSite);
        const TemporaryJump manJump(kManTowersAddress, &manNoTowers);
        setLocalPlayer(localPlayer);
        uint32_t playerAi[4] = {0, 0, 0, 1};
        void* sector[4] = {nullptr, playerAi};
        uint8_t agent[0x30] = {};
        writeAt<void*>(agent, 0x24, sector);
        sentOrders.clear();
        readAt<uint32_t(__fastcall*)(void*, void*, uint32_t, uint32_t)>(gameImage, kManTowersEntryAddress)(
            agent, nullptr, time, 0);
        return sentOrders;
    }

private:
    int addObject(FakeBuilding& object, int x, int y) {
        const int number = static_cast<int>(objects_.size());
        writeAt(object.bytes, 0x08, static_cast<uint16_t>(number));
        writeAt(object.bytes, 0x18, (y << 16) | x);
        writeAt<void*>(gameImage, kObjectTableAddress + number * 4, object.bytes);
        return number;
    }

    std::vector<std::unique_ptr<FakeBuilding>> objects_;
    std::vector<std::unique_ptr<std::array<uint8_t, 0x200>>> roles_;
    uint8_t info_[0x200] = {};
};

void testDefence() {
    std::puts("-- defence of computer players");
    const Order buildTower{kBuildOrder, kBigTowerJob, (kValidSiteRow << 16) | kValidSiteColumn, 1};
    {
        DefenceScene scene;
        scene.addSoldiers(1, 10);
        check(scene.plan(1000).empty(), "a small army builds no big tower");
        scene.addSoldiers(1, 40);
        check(scene.plan(1100).empty(), "plans take time");
        check(scene.plan(2000, 1).empty(), "the player at this computer decides alone");
        check(scene.plan(3000) == std::vector{buildTower}, "a big army builds a big tower at its outpost");
    }
    {
        DefenceScene scene;
        scene.addSoldiers(1, 50);
        scene.addBuilding(1, kBigTowerJob, 102, 102, kSiteRoleVtableAddress);
        check(scene.plan(4000).empty(), "the next tower waits until the last one is finished");
    }
    {
        DefenceScene scene;
        scene.addSoldiers(1, 50);
        const int tower = scene.addBuilding(1, kBigTowerJob, 102, 102, kTowerRoleVtableAddress);
        check(scene.plan(5000) == std::vector{buildTower, Order{kFillTowerOrder, tower, -1, 1}},
              "a finished tower is filled and gets a neighbour");
        scene.addBuilding(1, kBigTowerJob, 104, 104, kTowerRoleVtableAddress);
        scene.addBuilding(1, kBigTowerJob, 106, 106, kTowerRoleVtableAddress);
        check(scene.plan(6000) == std::vector{Order{kFillTowerOrder, tower, -1, 1}}, "three big towers are enough");
        check(scene.plan(100).size() == 1, "loading an older game does not stop the plans");
    }
}

int getGuardDirection(int playerNumber, uint16_t soldierType) {
    FakeBuilding soldier(playerNumber, soldierType, nullptr);
    uint8_t role[0x80] = {};
    role[0x2E] = 5;
    reinterpret_cast<void(__fastcall*)(void*, void*, void*)>(gameImage + kTowerShotAddress)(role, nullptr,
                                                                                            soldier.bytes);
    return role[0x2E];
}

void testGuards() {
    std::puts("-- archers on towers");
    check(getGuardDirection(1, kBowmanType) == 5, "player 1 archers look where they did");
    check(getGuardDirection(2, kBowmanType) == 2, "player 2 archers all look the same way");
    check(getGuardDirection(2, kSwordsmanType) == 5, "player 2 swordsmen look where they did");
}

LONG WINAPI reportCrash(EXCEPTION_POINTERS* crash) {
    const auto place = static_cast<uint8_t*>(crash->ExceptionRecord->ExceptionAddress);
    std::printf("FAIL  crash at %p (game code +%X), memory %X, eax %lX ecx %lX edi %lX\n", static_cast<void*>(place),
                static_cast<unsigned>(place - gameImage), static_cast<unsigned>(crash->ExceptionRecord->ExceptionInformation[1]),
                crash->ContextRecord->Eax, crash->ContextRecord->Ecx, crash->ContextRecord->Edi);
    return EXCEPTION_EXECUTE_HANDLER;
}

}  // namespace

int main(int argumentCount, char** arguments) {
    if (argumentCount != 4) {
        std::puts("Usage: hook_test <S4_Main.exe> <Gfx directory> <CustomRaces directory>");
        return 2;
    }
    // Keeps the last lines when the game's code crashes.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(&reportCrash);
    gameImage = mapGameImage(arguments[1]);
    GraphicsFiles romanBuildings(std::string(arguments[2]) + "\\" + std::to_string(kRomanBuildingFile));
    auto manager = createGfxManager(romanBuildings);
    romanBuildingJobs = romanBuildings.jobs.data();
    *reinterpret_cast<uint8_t**>(gameImage + kGfxManagerPointerAddress) = manager.data();

    const auto originalTower = getPicture(2, kBigTowerJob, kFinishedAndFrontWallFlags);
    const auto originalUncovered = getPicture(2, kUncoveredBuildingJob, kFinishedFlags);
    check(getImageNumber(originalTower.mainImage) == 7610, "unmodified game code returns the Roman tower");
    check(isDecodedWithinItsRows(originalTower.mainImage, originalTower.palette),
          "game decoder stops after the Roman tower");

    const auto musicPlayer = &recordMusic;
    std::memcpy(gameImage + kOpenStreamEntryAddress, &musicPlayer, sizeof(musicPlayer));
    testOriginalLocalSlot();
    const std::string racesDirectory(arguments[3]);
    check(startCustomRaces(gameImage, std::wstring(racesDirectory.begin(), racesDirectory.end())), "hooks install");
    check(isSamePicture(getPicture(1, kBigTowerJob, kFinishedAndFrontWallFlags), originalTower),
          "player 1 keeps the Roman tower");
    testCustomBuilding(kBigTowerJob, kFirstCustomImageNumber, "big tower");
    testCustomBuilding(kSmallTowerJob, kFirstCustomImageNumber + 3, "small tower");
    testCustomBuilding(kCastleJob, kFirstCustomImageNumber + 6, "castle");
    testCastleTowersAreHidden();
    testPlacement();
    const RacePack pack = loadRacePack(racesDirectory);
    testFinishedCastle(pack);
    testAnimations(pack);
    testFlagOfProductionBuilding(pack);
    testDoors();
    testTowerDoors();
    testWorkersOfOldBuildings();
    InterfaceFiles romanInterface(std::string(arguments[2]) + "\\" + std::to_string(kRomanInterfaceFile));
    testInterfacePictures(manager, romanInterface, pack);
    testPlacementPreview();
    testClicks();
    testSmoke();
    testWorkerSteps();
    testUnits(pack, arguments[2]);
    testMusic();
    testSounds();
    testRaceSteps();
    testCrashGuard();
    testGameData(std::string(arguments[2]) + "\\..");
    testBreweryInMenu();
    testPilePictures(pack);
    testNeededGoods(pack);
    testNewPiles();
    testGoodsShares();
    testSpells();
    testPriestSpells();
    testPrices();
    testForester();
    testShields();
    testGuards();
    testDefence();
    {
        const TemporaryJump destroyJump(kDestroySettingsAddress, &returnAtOnce);
        testLocalSlot();
        testRandomRaces();
        testRaceMenu(manager, arguments[2], racesDirectory);
    }
    for (const int job : kProductionBuildingJobs) {
        testProductionBuilding(job);
    }
    check(isSamePicture(getPicture(2, kUncoveredBuildingJob, kFinishedFlags), originalUncovered),
          "player 2 building that is not in the pack stays Roman");

    std::vector<uint8_t> otherProgram(0x12C0000);
    check(!startCustomRaces(otherProgram.data(), std::wstring(racesDirectory.begin(), racesDirectory.end())),
          "unknown game version is left alone");
    std::printf("%d failure(s)\n", failureCount);
    return failureCount == 0 ? 0 : 1;
}
