#include "goods_hook.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <tuple>

#include "building_images.h"
#include "code_patch.h"

namespace {

// Addresses belong to The Settlers IV History Edition 2.50.1516.0, relative to the program's image base.
constexpr uintptr_t kGetPilePictureAddress = 0x16F690;
constexpr uintptr_t kGetPilePictureCallAddresses[] = {0x1467DE, 0x146EFE, 0x14B871, 0x14FE08, 0x152932, 0x15A4CA};
// Most buildings draw the goods they need without the function above. They fill in the position after the call.
constexpr uintptr_t kGetGoodsPictureAddress = 0x623C0;
constexpr uintptr_t kPileInEdiCallAddresses[] = {0x13510B, 0x14B8D1, 0x15088B, 0x15946E, 0x15A531};
constexpr uintptr_t kPileInEbxCallAddresses[] = {0x14D24E, 0x14D2FB};
// Entry of the piles' virtual function table that gives the picture of a pile on the ground.
constexpr uintptr_t kPictureOnGroundEntryAddress = 0xC5A7D0;
constexpr uintptr_t kGetPictureOnGroundAddress = 0x16F620;
constexpr size_t kPilesInPictureStart = 0x218;
constexpr size_t kPilesInPictureEnd = 0x400;
constexpr size_t kPilePositionOffset = 0x18;
constexpr size_t kPileGoodOffset = 0x40;
constexpr size_t kPileBuildingOffset = 0x4E;

// The call that creates the piles of a new building; the building is an argument of the calling function.
constexpr uintptr_t kCreatePileAddress = 0x1708A0;
constexpr uintptr_t kCreatePileCallAddress = 0x134906;

// Lists the buildings that share a good, from a map in every sector: building, good, share.
constexpr uintptr_t kListConsumersAddress = 0xC5290;
constexpr uintptr_t kListConsumersCallAddresses[] = {0xD5C98, 0xD5E0F, 0xDFA59, 0xEBE12};
constexpr uintptr_t kFindOrAddBuildingAddress = 0xC95B0;
constexpr uintptr_t kFindOrAddGoodAddress = 0xC96D0;
constexpr uint8_t kFindOrAddCode[] = {0x55, 0x8B, 0xEC, 0x53, 0x8B, 0xD9, 0x8B, 0x4D};
constexpr size_t kPrioritiesInSectorOffset = 0x218;
constexpr size_t kSectorOwnerOffset = 0x12;
constexpr size_t kBuildingMapOffset = 0x04;
constexpr size_t kNodeValueOffset = 0x14;
// The list of the calling functions has room for five buildings.
constexpr int kMaxConsumerCount = 5;

struct Consumer {
    int building;
    int share;
};

struct PileMove {
    GoodsPicture* picture;
    PicturePosition position;
};

using GetGoodsPictureFunction = void(__stdcall*)(GoodsPicture* picture, int good, int amount, int frame);
using GetPilePictureFunction = void(__fastcall*)(void* pile, void*, GoodsPicture* picture);
using GetPictureOnGroundFunction = GameObjectPicture*(__fastcall*)(void* pile, void*);
using ListConsumersFunction = int(__fastcall*)(uint8_t* priorities, void*, int good, Consumer* consumers);
using FindOrAddFunction = void(__fastcall*)(void* map, void*, uint8_t** node, const int* key);

GoodsCallbacks callbacks{};
GetPilePictureFunction getPilePicture = nullptr;
GetGoodsPictureFunction getGoodsPicture = nullptr;
GetPictureOnGroundFunction getOriginalPictureOnGround = nullptr;
std::vector<PileMove> pendingMoves;
ListConsumersFunction listConsumers = nullptr;
FindOrAddFunction findOrAddBuilding = nullptr;
FindOrAddFunction findOrAddGood = nullptr;
void* createPile = nullptr;

// How far the picture has to move from the tile of the pile.
PicturePosition getPictureShift(const void* pile, const void* building, const PilePlace& place) {
    const PicturePosition pilePoint = getMapPoint(readField<int32_t>(pile, kPilePositionOffset));
    const PicturePosition buildingPoint = getMapPoint(getBuildingPosition(building));
    return {buildingPoint.x + place.picture.x - pilePoint.x, buildingPoint.y + place.picture.y - pilePoint.y};
}

const PilePlace* findPicturePlace(const void* pile, const BuildingKind& kind) {
    const PilePlace* place = callbacks.findPile(kind, readField<uint8_t>(pile, kPileGoodOffset));
    return place != nullptr && place->picture.x != kKeepPicture ? place : nullptr;
}

// The game draws piles on the ground at their tile, so only the picture itself can be moved.
const uint8_t* getShiftedImage(const uint8_t* image, const PicturePosition& shift) {
    static std::map<std::tuple<const uint8_t*, int, int>, std::vector<uint8_t>> shiftedImages;
    std::vector<uint8_t>& shifted = shiftedImages[{image, shift.x, shift.y}];
    if (shifted.empty()) {
        shifted.assign(image, image + getImageSize(image));
        const ImageHeader header = readImageHeader(image);
        writeField(shifted.data(), offsetof(ImageHeader, left), static_cast<int16_t>(header.left - shift.x));
        writeField(shifted.data(), offsetof(ImageHeader, top), static_cast<int16_t>(header.top - shift.y));
    }
    return shifted.data();
}

void applyCustomRaceOnGround(const void* pile, GameObjectPicture& picture) {
    const void* building = findBuilding(readField<uint16_t>(pile, kPileBuildingOffset));
    if (building == nullptr || picture.mainImage == nullptr) {
        return;
    }
    const BuildingKind kind = getBuildingKind(building);
    GoodsPicture goods{picture.mainImage, picture.palette, {}};
    callbacks.onPicture(kind.playerNumber, goods);
    const PilePlace* place = findPicturePlace(pile, kind);
    if (place != nullptr && hasLargeHeader(goods.image)) {
        const PicturePosition shift = getPictureShift(pile, building, *place);
        const bool isAtPlace = shift == PicturePosition{0, 0};
        goods.image = isAtPlace ? goods.image : getShiftedImage(goods.image, shift);
    }
    picture.mainImage = goods.image;
    picture.palette = goods.palette;
}

GameObjectPicture* __fastcall getPictureOnGround(void* pile, void* unusedEdx) {
    GameObjectPicture* picture = getOriginalPictureOnGround(pile, unusedEdx);
    if (picture != nullptr) {
        applyCustomRaceOnGround(pile, *picture);
    }
    return picture;
}

// For piles that are drawn with their building, at a position relative to it.
// Changes the picture and returns true if the pile has a place of its own.
bool applyCustomRace(const void* pile, GoodsPicture& picture, PicturePosition& position) {
    const void* building = findBuilding(readField<uint16_t>(pile, kPileBuildingOffset));
    if (building == nullptr || picture.image == nullptr) {
        return false;
    }
    const BuildingKind kind = getBuildingKind(building);
    callbacks.onPicture(kind.playerNumber, picture);
    const PilePlace* place = findPicturePlace(pile, kind);
    if (place != nullptr) {
        position = place->picture;
    }
    return place != nullptr;
}

void __fastcall getPilePictureWithCustomRace(void* pile, void* unusedEdx, GoodsPicture* picture) {
    getPilePicture(pile, unusedEdx, picture);
    applyCustomRace(pile, *picture, picture->position);
}

void __stdcall getGoodsPictureWithCustomRace(void* pile, GoodsPicture* picture, int good, int amount, int frame) {
    getGoodsPicture(picture, good, amount, frame);
    PicturePosition position{};
    if (applyCustomRace(pile, *picture, position)) {
        pendingMoves.push_back({picture, position});
    }
}

// Both put the pile, which the calling code holds in a register, in front of the arguments.
__declspec(naked) void getPictureOfPileInEdi() {
    __asm {
        pop eax
        push edi
        push eax
        jmp getGoodsPictureWithCustomRace
    }
}

__declspec(naked) void getPictureOfPileInEbx() {
    __asm {
        pop eax
        push ebx
        push eax
        jmp getGoodsPictureWithCustomRace
    }
}

struct CreatePileArguments {
    int x;
    int y;
    int good;
};

void __cdecl moveNewPile(const void* building, CreatePileArguments* arguments) {
    const PilePlace* place = callbacks.findPile(getBuildingKind(building), arguments->good);
    if (place != nullptr) {
        const PicturePosition buildingTile = getTile(getBuildingPosition(building));
        arguments->x = buildingTile.x + place->tile.x;
        arguments->y = buildingTile.y + place->tile.y;
    }
}

__declspec(naked) void createPileWithCustomRace() {
    __asm {
        pushad
        lea eax, [esp + 36]
        push eax
        push dword ptr [ebp + 8]
        call moveNewPile
        add esp, 8
        popad
        jmp createPile
    }
}

// The other buildings give up a part of their shares, so that all of them together stay at 100 percent.
void addConsumer(uint8_t* priorities, const GoodsShare& share, Consumer* consumers, int count) {
    for (int i = 0; i < count; ++i) {
        uint8_t* node = nullptr;
        findOrAddBuilding(priorities + kBuildingMapOffset, nullptr, &node, &consumers[i].building);
        findOrAddGood(node + kNodeValueOffset, nullptr, &node, &share.good);
        writeField(node, kNodeValueOffset, consumers[i].share * (100 - share.percent) / 100);
    }
    uint8_t* node = nullptr;
    findOrAddBuilding(priorities + kBuildingMapOffset, nullptr, &node, &share.building);
    findOrAddGood(node + kNodeValueOffset, nullptr, &node, &share.good);
    writeField(node, kNodeValueOffset, static_cast<int>(share.percent));
}

bool isConsumer(const GoodsShare& share, const Consumer* consumers, int count) {
    return std::any_of(consumers, consumers + count,
                       [&share](const Consumer& consumer) { return consumer.building == share.building; });
}

// Works for saves from before the building existed too, because it looks at every request.
int __fastcall listConsumersWithCustomRace(uint8_t* priorities, void* unusedEdx, int good, Consumer* consumers) {
    int count = listConsumers(priorities, unusedEdx, good, consumers);
    const int playerNumber = readField<uint8_t>(priorities - kPrioritiesInSectorOffset, kSectorOwnerOffset);
    for (const GoodsShare& share : callbacks.findShares(playerNumber, good)) {
        if (count < kMaxConsumerCount && !isConsumer(share, consumers, count)) {
            addConsumer(priorities, share, consumers, count);
            count = listConsumers(priorities, unusedEdx, good, consumers);
        }
    }
    return count;
}

template <size_t callCount>
bool areCallsTo(const uint8_t* gameImageBase, const uintptr_t (&callAddresses)[callCount], uintptr_t function) {
    return std::all_of(std::begin(callAddresses), std::end(callAddresses), [=](uintptr_t address) {
        return isCallTo(gameImageBase + address, gameImageBase + function);
    });
}

template <size_t callCount>
bool redirectCalls(uint8_t* gameImageBase, const uintptr_t (&callAddresses)[callCount], const void* handler) {
    return std::all_of(std::begin(callAddresses), std::end(callAddresses),
                       [=](uintptr_t address) { return redirectCall(gameImageBase + address, handler); });
}

}  // namespace

void placePilesInPicture(const void* buildingPicture) {
    const auto start = static_cast<const uint8_t*>(buildingPicture);
    for (const PileMove& move : pendingMoves) {
        const auto picture = reinterpret_cast<const uint8_t*>(move.picture);
        if (picture >= start + kPilesInPictureStart && picture < start + kPilesInPictureEnd) {
            move.picture->position = move.position;
        }
    }
    pendingMoves.clear();
}

bool isGoodsCodeSupported(const uint8_t* gameImageBase) {
    const uint8_t* pictureEntry = gameImageBase + kPictureOnGroundEntryAddress;
    return isReadable(pictureEntry, sizeof(void*)) &&
           readField<const uint8_t*>(pictureEntry, 0) == gameImageBase + kGetPictureOnGroundAddress &&
           areCallsTo(gameImageBase, kGetPilePictureCallAddresses, kGetPilePictureAddress) &&
           areCallsTo(gameImageBase, kPileInEdiCallAddresses, kGetGoodsPictureAddress) &&
           areCallsTo(gameImageBase, kPileInEbxCallAddresses, kGetGoodsPictureAddress) &&
           areCallsTo(gameImageBase, kListConsumersCallAddresses, kListConsumersAddress) &&
           isCallTo(gameImageBase + kCreatePileCallAddress, gameImageBase + kCreatePileAddress) &&
           hasBytes(gameImageBase + kFindOrAddBuildingAddress, kFindOrAddCode, sizeof(kFindOrAddCode)) &&
           hasBytes(gameImageBase + kFindOrAddGoodAddress, kFindOrAddCode, sizeof(kFindOrAddCode));
}

bool installGoodsHooks(uint8_t* gameImageBase, const GoodsCallbacks& goodsCallbacks) {
    callbacks = goodsCallbacks;
    getPilePicture = reinterpret_cast<GetPilePictureFunction>(gameImageBase + kGetPilePictureAddress);
    getGoodsPicture = reinterpret_cast<GetGoodsPictureFunction>(gameImageBase + kGetGoodsPictureAddress);
    getOriginalPictureOnGround =
        reinterpret_cast<GetPictureOnGroundFunction>(gameImageBase + kGetPictureOnGroundAddress);
    const GetPictureOnGroundFunction pictureOnGroundHook = &getPictureOnGround;
    listConsumers = reinterpret_cast<ListConsumersFunction>(gameImageBase + kListConsumersAddress);
    findOrAddBuilding = reinterpret_cast<FindOrAddFunction>(gameImageBase + kFindOrAddBuildingAddress);
    findOrAddGood = reinterpret_cast<FindOrAddFunction>(gameImageBase + kFindOrAddGoodAddress);
    createPile = gameImageBase + kCreatePileAddress;
    return redirectCalls(gameImageBase, kGetPilePictureCallAddresses, &getPilePictureWithCustomRace) &&
           redirectCalls(gameImageBase, kPileInEdiCallAddresses, &getPictureOfPileInEdi) &&
           redirectCalls(gameImageBase, kPileInEbxCallAddresses, &getPictureOfPileInEbx) &&
           redirectCalls(gameImageBase, kListConsumersCallAddresses, &listConsumersWithCustomRace) &&
           redirectCall(gameImageBase + kCreatePileCallAddress, &createPileWithCustomRace) &&
           writeProtected(gameImageBase + kPictureOnGroundEntryAddress, &pictureOnGroundHook,
                          sizeof(pictureOnGroundHook));
}
