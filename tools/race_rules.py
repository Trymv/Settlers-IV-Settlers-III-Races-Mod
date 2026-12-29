"""The part of a race pack with goods, additional buildings, texts and game data.

Layout: the image list of the goods pictures; the piles, each with base race, building, good, tile x and y,
picture x and y (KEEP_PICTURE leaves the picture where the pile is); the additional buildings, each with its number,
the building it replaces and its picture for the distribution of goods; the goods shares, each with building,
good and percent; the texts, each with number, size and characters; the game data,
each with file name, race and entries, all three with their size; the spells of soldiers and priests; the prices,
each with base race, building, stone, boards and gold; and whether the race builds on desert and where its guards look.
"""
import os
import re
import struct
from color_palettes import PaletteMatcher, create_palette, encode_palette
from interface_pictures import crop_to_opaque, draw_inside
from placed_image import OPAQUE, draw_above, read_placed_image, scale_to_common_canvas
from png_image import RgbaImage
from settlers3_graphics import Settlers3GraphicsFile, Settlers3ShadowFile
from settlers4_graphics import Settlers4GraphicsFile, Settlers4InterfaceFile
from unit_pack import read_picture_number

GOODS_GRAPHICS_FILE = 3
GAME_DATA_DIRECTORY = os.path.join("..", "GameData")
# Pictures of goods have another type than those of buildings.
GOODS_TYPE_AND_FLAGS = 0x0601
TILE_WIDTH = 24
TILE_HEIGHT = 12
KEEP_PICTURE = -2 ** 31
OUTLINE_COLOR = (0, 0, 0, OPAQUE)
GLOW_COLOR = (222, 206, 165, OPAQUE)
NEIGHBOURS = ((1, 0), (-1, 0), (0, 1), (0, -1))
OUTLINE_WIDTH = 2
# In the order of the game's numbers, which start at 1.
GOODS = ("AGAVE", "AMMO", "ARMOR", "AXE", "BATTLEAXE", "BLOWGUN", "BOARD", "BOW", "BREAD", "COAL", "FISH", "FLOUR",
         "GOAT", "GOLDBAR", "GOLDORE", "GRAIN", "GUNPOWDER", "HAMMER", "HONEY", "IRONBAR", "IRONORE", "LOG", "MEAD",
         "MEAT", "PICKAXE", "PIG", "ROD", "SAW", "SCYTHE", "SHEEP", "SHOVEL", "STONE", "SULFUR", "SWORD", "TEQUILA",
         "WATER", "WINE")


def get_good_number(name):
    return GOODS.index(name) + 1


def get_tile_position(tile):
    """The place of a tile on the screen, relative to the building's map point."""
    return TILE_WIDTH * tile[0] - TILE_WIDTH // 2 * tile[1], TILE_HEIGHT * tile[1]


def get_moved_piles(building):
    """Tiles of the piles that lie elsewhere than in the original building, keyed by good."""
    return {good: tuple(place[:2])
            for good, place in {**building.get("piles", {}), **building.get("pilesOfNewBuildings", {})}.items()}


def encode_piles(buildings, race_ids):
    """Settlers who look for the pile themselves need the pile's own place, so its picture can't be moved."""
    records = []
    for building in buildings:
        owner = (race_ids.index(building["baseRace"]), building["baseJob"])
        for good, place in building.get("piles", {}).items():
            picture = place[2:] or get_tile_position(place)
            records.append(struct.pack("<7i", *owner, get_good_number(good), *place[:2], *picture))
        for good, tile in building.get("pilesOfNewBuildings", {}).items():
            records.append(struct.pack("<7i", *owner, get_good_number(good), *tile, KEEP_PICTURE, KEEP_PICTURE))
    return records


def encode_extra_buildings(extra_buildings):
    return [struct.pack("<3i", extra["building"], extra["replacedBuilding"], extra["distributionPicture"])
            for extra in extra_buildings]


def encode_goods_shares(extra_buildings):
    return [struct.pack("<3i", extra["building"], get_good_number(good), percent)
            for extra in extra_buildings for good, percent in extra["goodsShares"].items()]


def encode_soldier_spells(soldier_spells):
    return [struct.pack("<5i", settler_type, spells["maximumRange"], spells["projectilePicture"],
                        spells["hitPicture"], spells["healPicture"])
            for spells in soldier_spells for settler_type in spells["settlerTypes"]]


def encode_priest_spells(priest_spells, race_ids):
    return [struct.pack("<10i", spell["slot"], race_ids.index(spell["sourceRace"]), spell["sourceSlot"],
                        spell["radius"], spell["limit"], spell["seconds"], spell["areaPicture"], spell["sound"],
                        spell["soldierPicture"], spell.get("grainFieldCount", 0))
            for spell in priest_spells]


def encode_building_costs(costs, buildings, race_ids):
    """The prices of buildings, given by the names of the buildings."""
    owners = {building["name"]: (race_ids.index(building["baseRace"]), building["baseJob"]) for building in buildings}
    return [struct.pack("<5i", *owners[name], cost["stone"], cost["boards"], cost["gold"])
            for name, cost in costs.items()]


def encode_race_traits(race):
    """Whether the race builds and plants on desert, and where its archers on towers look."""
    return struct.pack("<2i", race["isDesertRace"], race["guardDirection"])


def encode_sized(content):
    return struct.pack("<I", len(content)) + content


def encode_texts(texts):
    return [struct.pack("<I", int(number, 0)) + encode_sized(text.encode("cp1252")) for number, text in texts.items()]


def read_game_entry(settlers4_directory, source):
    """The text of one entry of the player's own game, so that it doesn't have to be shared with the mod."""
    path = os.path.join(settlers4_directory, GAME_DATA_DIRECTORY, source["file"])
    with open(path, encoding="latin-1") as game_file:
        race = re.search(rf'<race id *= *"{source["race"]}">.*?</race>', game_file.read(), re.DOTALL)
    entry = race and re.search(rf'[ \t]*<(\w+) id="{source["entry"]}">.*?</\1>\n', race[0], re.DOTALL)
    if not entry:
        raise ValueError(f"{source['entry']} of {source['race']} not found in {source['file']}")
    return entry[0]


def read_entries(entry, race_directory, settlers4_directory):
    if "copiedFrom" in entry:
        return read_game_entry(settlers4_directory, entry["copiedFrom"])
    with open(os.path.join(race_directory, entry["entriesFile"]), encoding="ascii") as entries_file:
        return entries_file.read()


def encode_game_data(game_data, race_directory, settlers4_directory):
    records = []
    for entry in game_data:
        entries = read_entries(entry, race_directory, settlers4_directory)
        records.append(b"".join(encode_sized(text.encode()) for text in (entry["gameFile"], entry["race"], entries)))
    return records


def read_original_pile_numbers(settlers4_directory, good):
    """Numbers of the pictures for one good up to a full pile."""
    graphics = Settlers4GraphicsFile(settlers4_directory, GOODS_GRAPHICS_FILE)
    return [read_picture_number(graphics, frame)
            for direction in graphics.get_direction_indexes(get_good_number(good))
            if graphics.direction_offsets[direction]
            for frame in graphics.get_frame_indexes(direction)]


def create_pile_pictures(settlers3_directory, description):
    path = os.path.join(settlers3_directory, description["sourceGraphics"])
    sprites, shadows = Settlers3GraphicsFile(path), Settlers3ShadowFile(path)
    sequence = description["sequence"]
    pictures = [draw_above(read_placed_image(sprites, sequence, frame), read_placed_image(shadows, sequence, frame))
                for frame in range(len(sprites.read_frame_offsets(sequence)))]
    return scale_to_common_canvas(pictures, description["scale"])


class GoodsPictures:
    """Pictures of piles and their symbols in the menus, with one palette for each of the two kinds."""

    def __init__(self, race, settlers3_directory, settlers4_directory):
        self.goods = race["goods"]
        self.piles = {good: create_pile_pictures(settlers3_directory, description)
                      for good, description in self.goods.items()}
        self.originals = Settlers4InterfaceFile(settlers4_directory, race["interfaceGraphicsFile"])
        self.settlers4_directory = settlers4_directory

    def encode_piles(self, palette_index, first_image_number, encode_image, encode_record):
        """The palette and the image records."""
        numbered = []
        for good, pictures in self.piles.items():
            original_numbers = read_original_pile_numbers(self.settlers4_directory, good)
            if len(original_numbers) != len(pictures):
                raise ValueError(f"{good} needs {len(original_numbers)} pictures, not {len(pictures)}")
            numbered += zip(original_numbers, pictures)
        palette = create_palette([placed.image for _, placed in numbered])
        matcher = PaletteMatcher(palette)
        return encode_palette(palette), [
            encode_record(original, palette_index, encode_image(placed, matcher, number, GOODS_TYPE_AND_FLAGS))
            for number, (original, placed) in enumerate(numbered, first_image_number)]

    def create_symbols(self):
        """Pairs of (picture index, picture) for the menus."""
        return [(description["symbol"], self._create_symbol(good, description))
                for good, description in self.goods.items()]

    def _create_symbol(self, good, description):
        if "sameSymbolAs" in description:
            return self.originals.read_picture(description["sameSymbolAs"])
        original = self.originals.read_picture(description["symbol"])
        smaller = RgbaImage(original.width - OUTLINE_WIDTH, original.height - OUTLINE_WIDTH)
        symbol = RgbaImage(original.width, original.height)
        symbol.draw_image(draw_inside(crop_to_opaque(self.piles[good][0].image), smaller), 0, 0)
        return add_outline(add_outline(symbol, OUTLINE_COLOR, NEIGHBOURS), GLOW_COLOR, ((-1, -1),))


def add_outline(image, color, steps):
    """Colours the empty pixels that have a drawn one in one of the given directions."""
    outlined = RgbaImage(image.width, image.height)
    outlined.draw_image(image, 0, 0)
    for y in range(image.height):
        for x in range(image.width):
            if image.get_pixel(x, y)[3] != OPAQUE and has_drawn_neighbour(image, x, y, steps):
                outlined.set_pixel(x, y, color)
    return outlined


def has_drawn_neighbour(image, x, y, steps):
    return any(0 <= x + step_x < image.width and 0 <= y + step_y < image.height
               and image.get_pixel(x + step_x, y + step_y)[3] == OPAQUE for step_x, step_y in steps)
