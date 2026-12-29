"""Usage: build_race_pack.py <race json> <Settlers III GFX dir> <Settlers IV Gfx dir> <output .s4race> <preview png>

Pack layout (little endian): "S4RACE11", palette count, palettes of 4 x 256 RGB565 colours,
image count, then per image: original image number, palette index (-1 hides the image), size, data,
placement count, then per placement: original finished image number, flag move, soldier count, soldier moves.
Then the door count, and per door: base race index, building number, door tile x and y.
Then the smoke count, and per smoke: base race index, building number, smoke move.
Then the worker route count, and per route: base race index, building number, step count,
and per step: tile x, tile y, direction (-1 keeps the last one), visibility (0 hides, 1 shows, -1 changes nothing).
Then the number of the interface graphics file, picture count, and pictures like the images above,
with the picture's place in that file as original number.
Then the units and the sounds, whose layouts are described in unit_pack.py and sound_pack.py.
Then the base race index and the image list with the symbol for the menu that chooses a race.
Last come goods, additional buildings, texts and game data, whose layout is described in race_rules.py.
A move is original x, original y, new x, new y, relative to the building's map point.
"""
import hashlib
import json
import math
import os
import pickle
import struct
import sys
import xml.etree.ElementTree as ElementTree
from concurrent.futures import ProcessPoolExecutor
from color_palettes import (SHADOW_INDEX, TRANSPARENT_INDEX, PaletteMatcher, create_palette, encode_palette, encode_row)
from composed_pictures import ComposedPictures
from interface_pictures import create_interface_pictures
from menu_picture import create_menu_symbol
from placed_image import (OPAQUE, PlacedImage, draw_above, is_inside_polygon, read_placed_image,
                          scale_to_common_canvas, tint)
from png_image import RgbaImage
from progress import map_with_progress
from race_rules import (GoodsPictures, encode_building_costs, encode_extra_buildings, encode_game_data,
                        encode_goods_shares, encode_piles, encode_priest_spells, encode_race_traits,
                        encode_soldier_spells, encode_texts, get_moved_piles)
from sound_pack import encode_sounds
from spell_icons import create_spell_icons
from settlers3_graphics import SHADOW_COLOR, Settlers3GraphicsFile, Settlers3ShadowFile
from unit_pack import encode_units
from unit_portraits import create_portraits
from settlers4_graphics import LARGE_FRAME_HEADER_SIZE, Settlers4GraphicsFile, Settlers4InterfaceFile

PACK_MAGIC = b"S4RACE11"
HIDDEN_PALETTE_INDEX = -1
# The order of the races inside the game.
RACE_IDS = ("RACE_ROMAN", "RACE_VIKING", "RACE_MAYA", "RACE_DARK", "RACE_TROJAN")
# The game's own image numbers end below 20000, and its texture cache needs unique ones.
FIRST_CUSTOM_IMAGE_NUMBER = 20000
IMAGE_TYPE_AND_FLAGS = 0x0801
INTERFACE_IMAGE_TYPE = 1
# An empty shadow run clears the rest of the current row and ends the image. Without it, the renderer
# draws whatever follows in memory; after a completed last row, it clears one row too many.
IMAGE_END_MARKER = b"\x01\x00"
BITS_PER_ROW = 32
NEIGHBOUR_STEPS = ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1))
FINISHED_LAYER = 1
CONSTRUCTION_LAYER = 0
TILE_WIDTH = 24
TILE_HEIGHT = 12
# The six directions a settler can walk in, as (x, y) in pixels, in the order of the game's numbers.
WALK_DIRECTIONS = ((24, 0), (12, 12), (-12, 12), (-24, 0), (-12, -12), (12, -12))
KEEP_DIRECTION = -1
KEEP_VISIBILITY = -1
GOOD_PREFIX = "GOOD_"
WALK_TASK = "CEntityTask::GO_VIRTUAL"
# Settings that don't change any picture.
UNDRAWN_SETTINGS = ("door", "smoke", "workerRoutes", "piles", "pilesOfNewBuildings")
# Leaves half of the processor to the user.
# One processor stays free for the rest of the computer, and Windows allows no more than 61 workers.
MAX_WORKER_COUNT = min(61, max(1, (os.cpu_count() or 2) - 1))
CACHE_DIRECTORY = os.path.join("build", "pack_cache")
# Full hashes would exceed the path length limit of Windows.
CACHE_KEY_LENGTH = 16
COMPOSING_TOOL_FILE = "composed_pictures.py"
TOOL_FILES = ("build_race_pack.py", "color_palettes.py", "interface_pictures.py",
              "placed_image.py", "png_image.py", "settlers3_graphics.py", "settlers4_graphics.py")
BUILDING_INFO_PATH = os.path.join("..", "GameData", "buildingInfo.xml")
JOB_INFO_PATH = os.path.join("..", "GameData", "jobInfo.xml")


def copy_areas(source, target, areas):
    """Copies the opaque pixels inside the areas; both images must share one canvas."""
    for y in range(source.image.height):
        for x in range(source.image.width):
            color = source.image.get_pixel(x, y)
            if color[3] == OPAQUE and any(is_inside_polygon(x - source.left, y - source.top, a) for a in areas):
                target.image.set_pixel(x, y, color)


def cover_area_with_neighbour(placed, area, shift):
    """Replaces the opaque pixels of an area by those next to it, to remove a detail from a surface."""
    original = PlacedImage(RgbaImage(placed.image.width, placed.image.height), placed.left, placed.top)
    original.image.draw_image(placed.image, 0, 0)
    for y in range(placed.image.height):
        for x in range(placed.image.width):
            offset_x, offset_y = x - placed.left, y - placed.top
            color = original.get_pixel_at_offset(offset_x + shift[0], offset_y + shift[1])
            if color[3] == OPAQUE and is_inside_polygon(offset_x, offset_y, area):
                placed.image.set_pixel(x, y, color)


def enlarge_canvas(placed, extra_width, extra_height):
    canvas = RgbaImage(placed.image.width + extra_width, placed.image.height + extra_height)
    canvas.draw_image(placed.image, 0, 0)
    return PlacedImage(canvas, placed.left, placed.top)


def move_part(placed, area, distance):
    """Moves a loose object, such as an anvil, to the right or down."""
    moved = enlarge_canvas(placed, *distance)
    part = RgbaImage(moved.image.width, moved.image.height)
    for y in range(moved.image.height):
        for x in range(moved.image.width):
            if is_inside_polygon(x - moved.left, y - moved.top, area):
                part.set_pixel(x, y, moved.image.get_pixel(x, y))
                moved.image.set_pixel(x, y, (0, 0, 0, 0))
    moved.image.draw_image(part, *distance)
    return moved


def fill_wall_gaps(layers, placed_by_key):
    """The game draws walls over soldiers, so gaps in a source wall would let soldiers show through."""
    for key, layer in layers.items():
        if "coverAreas" in layer:
            copy_areas(placed_by_key[int(layer["coverFromLayer"]), 0], placed_by_key[key], layer["coverAreas"])


def expand_animation(key, layer):
    """Returns the pictures of a layer, keyed by layer and animation frame."""
    if "animationFrames" not in layer:
        return {(int(key), 0): layer}
    return {(int(key), index): choose_animation_frame(layer, frame)
            for index, frame in enumerate(layer["animationFrames"])}


def choose_animation_frame(layer, frame):
    """In a layer of parts, every part shows the frame, except those that stand still at a frame of their own."""
    if "parts" in layer:
        return {**layer, "parts": [{"frame": frame, **part} for part in layer["parts"]]}
    return {**layer, "spriteFrame": frame}


def get_pictures(building):
    pictures = {}
    for key, layer in building["layers"].items():
        if "sameAs" not in layer:
            pictures.update(expand_animation(key, layer))
    return pictures


def get_copied_layers(building):
    """Pairs of (layer, layer whose picture it shares)."""
    return [(int(key), int(layer["sameAs"])) for key, layer in building["layers"].items() if "sameAs" in layer]


def get_first_image_numbers(buildings):
    """One for every building, and the next free one."""
    picture_counts = [len(get_pictures(building)) for building in buildings]
    return [FIRST_CUSTOM_IMAGE_NUMBER + sum(picture_counts[:index]) for index in range(len(buildings) + 1)]


def encode_list(records):
    return struct.pack("<I", len(records)) + b"".join(records)


def encode_image_record(original_number, palette_index, data):
    return struct.pack("<IiI", original_number, palette_index, len(data)) + data


def read_offset(element):
    return int(element.findtext("xOffset")), int(element.findtext("yOffset"))


def read_building_info(settlers4_directory, building):
    info_path = os.path.join(settlers4_directory, BUILDING_INFO_PATH)
    race = next(r for r in ElementTree.parse(info_path).getroot().iter("race")
                if r.get("id") == building["baseRace"])
    return next(b for b in race.iter("building") if b.get("id") == building["baseBuilding"])


def read_ground_tiles(building_info, area_name):
    """Tiles of one of the building's ground areas, stored as rows of bits, relative to its map point."""
    hotspot_x, hotspot_y = int(building_info.findtext("iHotSpotX")), int(building_info.findtext("iHotSpotY"))
    rows = [int(value.text) for value in building_info.find(area_name).iter("value")]
    return {(column - hotspot_x, row_index - hotspot_y) for row_index, row in enumerate(rows)
            for column in range(BITS_PER_ROW) if row >> (BITS_PER_ROW - 1 - column) & 1}


def get_neighbour_tiles(tile):
    """The ground is a grid of triangles, so every tile touches six others."""
    x, y = tile
    return {(x + step_x, y + step_y) for step_x, step_y in NEIGHBOUR_STEPS}


def find_reachable_tiles(start_tiles, open_tiles):
    reached = set(start_tiles)
    unexplored = list(start_tiles)
    while unexplored:
        new_tiles = (get_neighbour_tiles(unexplored.pop()) & open_tiles) - reached
        reached |= new_tiles
        unexplored.extend(new_tiles)
    return reached


def find_unreachable_piles(building_area, blocked_tiles, pile_tiles):
    """Piles that carriers can't reach from the ground around the building."""
    surrounding_tiles = {neighbour for tile in building_area for neighbour in get_neighbour_tiles(tile)} - building_area
    open_tiles = (building_area | pile_tiles) - blocked_tiles
    return pile_tiles - find_reachable_tiles(surrounding_tiles - blocked_tiles, open_tiles)


def read_pile_tiles(building, building_info):
    tiles = {pile.findtext("good").removeprefix(GOOD_PREFIX): read_offset(pile) for pile in building_info.iter("pile")}
    moved_piles = get_moved_piles(building)
    if not moved_piles.keys() <= tiles.keys():
        raise ValueError(f"{building['name']} has no pile for one of {list(moved_piles)}")
    return [*{**tiles, **moved_piles}.values()]


def check_piles(building, building_info):
    """Carriers need every pile on free ground of the building, on a tile of its own."""
    free_tiles = (read_ground_tiles(building_info, "buildingPosLines")
                  - read_ground_tiles(building_info, "blockPosLines"))
    pile_tiles = read_pile_tiles(building, building_info)
    if len(set(pile_tiles)) != len(pile_tiles) or not set(get_moved_piles(building).values()) <= free_tiles:
        raise ValueError(f"a pile of {building['name']} is not on free ground of the building")


def check_door(building, building_info):
    """Settlers would get stuck at a door that is blocked, that a neighbour building can block,
    or that takes the only way to a pile of goods."""
    door_tile = tuple(building["door"])
    building_area = read_ground_tiles(building_info, "buildingPosLines")
    blocked_tiles = read_ground_tiles(building_info, "blockPosLines")
    pile_tiles = set(read_pile_tiles(building, building_info))
    if door_tile not in building_area - blocked_tiles - pile_tiles:
        raise ValueError(f"the door of {building['name']} is not on free ground of the building")
    if find_unreachable_piles(building_area, blocked_tiles | {door_tile}, pile_tiles):
        raise ValueError(f"the door of {building['name']} closes the only way to a pile of goods")


def read_worker_steps(settlers4_directory, building):
    """Tasks of every job that belongs to the building, keyed by job."""
    job_names = [entry.text for entry in read_building_info(settlers4_directory, building).find("animLists")]
    race = next(element for element in ElementTree.parse(os.path.join(settlers4_directory, JOB_INFO_PATH)).iter()
                if element.get("id") == building["baseRace"])
    return {job.get("id"): [(node.findtext("task"), int(node.findtext("x")), int(node.findtext("y")))
                            for node in job.iter("node")]
            for job in race.iter("job") if job.get("id") in job_names}


def get_walk_direction(start, end):
    """The number of the direction that comes closest to the way between two tiles."""
    delta_x, delta_y = end[0] - start[0], end[1] - start[1]
    if (delta_x, delta_y) == (0, 0):
        return KEEP_DIRECTION
    way = (TILE_WIDTH * delta_x - TILE_WIDTH // 2 * delta_y, TILE_HEIGHT * delta_y)
    return max(range(len(WALK_DIRECTIONS)), key=lambda number: get_direction_similarity(way, WALK_DIRECTIONS[number]))


def get_direction_similarity(way, direction):
    return (way[0] * direction[0] + way[1] * direction[1]) / math.hypot(*direction)


def encode_worker_route(building, job_name, original_steps):
    """Steps are [x, y], [x, y, direction] or [x, y, direction, visibility]; walking settlers look where they go."""
    steps = building["workerRoutes"][job_name]
    if len(steps) != len(original_steps):
        raise ValueError(f"{job_name} of {building['name']} needs {len(original_steps)} steps, not {len(steps)}")
    record = struct.pack("<3i", RACE_IDS.index(building["baseRace"]), building["baseJob"], len(steps))
    previous_tile = steps[-1][:2]
    for step, (task, _, _) in zip(steps, original_steps):
        *tile, direction, visibility = step + [KEEP_DIRECTION, KEEP_VISIBILITY][len(step) - 2:]
        if task == WALK_TASK:
            direction = get_walk_direction(previous_tile, tile)
        record += struct.pack("<4i", *tile, direction, visibility)
        previous_tile = step[:2]
    return record


def encode_move(original_position, new_position):
    return struct.pack("<4i", *original_position, *new_position)


def move_image(placed, offset):
    """Moves the image relative to the building's map point."""
    return PlacedImage(placed.image, placed.left - offset[0], placed.top - offset[1])


def get_palette_index(color, matcher):
    if color[3] == OPAQUE:
        return matcher.find_index(color[:3])
    return SHADOW_INDEX if color[3] > 0 else TRANSPARENT_INDEX


def encode_rows(image, matcher):
    return [encode_row([get_palette_index(image.get_pixel(x, y), matcher) for x in range(image.width)])
            for y in range(image.height)]


def encode_interface_picture(image, matcher):
    """Unlike the pictures of the map, these have all their rows in front of the end marker."""
    header = struct.pack("<HHhhI", image.width, image.height, 0, 0, INTERFACE_IMAGE_TYPE)
    return header + b"".join(encode_rows(image, matcher)) + IMAGE_END_MARKER


def encode_interface_pictures(pictures, palette_index):
    """The shared palette of the pictures, and their records."""
    palette = create_palette([picture for _, picture in pictures])
    matcher = PaletteMatcher(palette)
    return encode_palette(palette), [
        encode_image_record(index, palette_index, encode_interface_picture(picture, matcher))
        for index, picture in pictures]


def encode_image(placed, matcher, image_number, type_and_flags=IMAGE_TYPE_AND_FLAGS):
    image = placed.image
    encoded = bytearray(struct.pack(
        "<HHhhHH", image.width, image.height, placed.left, placed.top, type_and_flags, image_number))
    rows = encode_rows(image, matcher)
    if rows[-1] != encode_row([TRANSPARENT_INDEX] * image.width):
        raise ValueError("the last row must be empty, because the end marker clears it")
    encoded += b"".join(rows[:-1])
    return bytes(encoded + IMAGE_END_MARKER)


class BuildingRecords:
    """Encoded pack content of one building."""

    def __init__(self, palette, images, placements, preview_images):
        self.interface_palette = encode_palette([])
        self.interface_images = []
        self.palette = palette
        self.images = images
        self.placements = placements
        self.preview_images = preview_images


def is_composed(building):
    return any("parts" in layer for layer in building["layers"].values())


def hash_inputs(race, building_index, first_image_number):
    building = {key: value for key, value in race["buildings"][building_index].items() if key not in UNDRAWN_SETTINGS}
    settings = [race["sourceGraphics"], race["scale"], race["interfaceGraphicsFile"], len(race["buildings"]), building,
                building_index, first_image_number]
    content = json.dumps(settings).encode()
    tool_files = TOOL_FILES + ((COMPOSING_TOOL_FILE,) if is_composed(building) else ())
    for file_name in tool_files:
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), file_name), "rb") as tool_file:
            content += tool_file.read()
    return hashlib.sha256(content).hexdigest()[:CACHE_KEY_LENGTH]


class RacePackBuilder:
    def __init__(self, race, settlers3_directory, settlers4_directory):
        self.race = race
        self.settlers3_directory = settlers3_directory
        source_path = os.path.join(settlers3_directory, race["sourceGraphics"])
        self.sprites = Settlers3GraphicsFile(source_path)
        self.shadows = Settlers3ShadowFile(source_path)
        self.settlers4_directory = settlers4_directory
        self.composed_pictures = ComposedPictures(settlers3_directory, settlers4_directory)
        self.preview_images = []

    def build(self):
        buildings = self.race["buildings"]
        # These find most mistakes in the race description, so they come before the slow pictures.
        positions = self._encode_doors() + self._encode_smokes() + self._encode_worker_routes()
        with ProcessPoolExecutor(MAX_WORKER_COUNT) as executor:
            results = map_with_progress(executor, "Buildings", self.encode_building_with_cache, range(len(buildings)),
                                        get_first_image_numbers(buildings)[:-1])
        self.preview_images = [image for result in results for image in result.preview_images]
        images = [image for result in results for image in result.images]
        placements = [placement for result in results for placement in result.placements]
        interface_images = [image for result in results for image in result.interface_images]
        palettes = [result.palette for result in results] + [result.interface_palette for result in results]
        portrait_palette, portraits = self._encode_portraits(len(palettes))
        palettes.append(portrait_palette)
        interface_images += portraits
        symbol_palette, symbols = self._encode_menu_symbol(len(palettes))
        palettes.append(symbol_palette)
        goods = GoodsPictures(self.race, self.settlers3_directory, self.settlers4_directory)
        pile_palette, pile_images = goods.encode_piles(len(palettes), get_first_image_numbers(buildings)[-1],
                                                       encode_image, encode_image_record)
        palettes.append(pile_palette)
        goods_symbol_palette, goods_symbols = encode_interface_pictures(goods.create_symbols(), len(palettes))
        palettes.append(goods_symbol_palette)
        interface_images += goods_symbols
        spell_palette, spell_symbols = self._encode_spell_symbols(len(palettes))
        palettes.append(spell_palette)
        interface_images += spell_symbols
        units = encode_units(self.race["units"], self.settlers3_directory, self.settlers4_directory, MAX_WORKER_COUNT)
        return (PACK_MAGIC + encode_list(palettes) + encode_list(images) + encode_list(placements) + positions
                + struct.pack("<I", self.race["interfaceGraphicsFile"]) + encode_list(interface_images) + units
                + encode_sounds(self.race["sounds"], self.settlers3_directory)
                + struct.pack("<I", RACE_IDS.index(self.race["baseRace"])) + encode_list(symbols)
                + encode_list(pile_images) + self._encode_rules())

    def _encode_rules(self):
        extra_buildings = self.race["extraBuildings"]
        return b"".join(map(encode_list, (
            encode_piles(self.race["buildings"], RACE_IDS), encode_extra_buildings(extra_buildings),
            encode_goods_shares(extra_buildings), encode_texts(self.race["texts"]),
            encode_game_data(self.race["gameData"], self.race["directory"], self.settlers4_directory),
            encode_soldier_spells(self.race["soldierSpells"]),
            encode_priest_spells(self.race["priestSpells"], RACE_IDS),
            encode_building_costs(self.race["buildingCosts"], self.race["buildings"], RACE_IDS)))) + encode_race_traits(self.race)

    def _encode_menu_symbol(self, palette_index):
        symbol = create_menu_symbol(self.settlers3_directory, self.race["menuSymbol"])
        return encode_interface_pictures([(0, symbol)], palette_index)

    def _encode_spell_symbols(self, palette_index):
        originals = Settlers4InterfaceFile(self.settlers4_directory, self.race["interfaceGraphicsFile"])
        icons = create_spell_icons(self.race["priestSpells"], self.race["spellBracketPicture"], originals)
        return encode_interface_pictures(icons, palette_index)

    def _encode_portraits(self, palette_index):
        originals = Settlers4InterfaceFile(self.settlers4_directory, self.race["interfaceGraphicsFile"])
        pictures = create_portraits(self.race["units"], self.settlers3_directory, originals)
        return encode_interface_pictures(pictures, palette_index)

    def _encode_doors(self):
        """The tiles where settlers enter and leave, relative to the building's map point."""
        doors = []
        for building in self.race["buildings"]:
            if get_moved_piles(building):
                check_piles(building, read_building_info(self.settlers4_directory, building))
            if "door" in building:
                check_door(building, read_building_info(self.settlers4_directory, building))
                doors.append(struct.pack("<4i", RACE_IDS.index(building["baseRace"]), building["baseJob"],
                                         *building["door"]))
        return encode_list(doors)

    def _encode_smokes(self):
        """The places above the chimneys: first the original one, then the new one."""
        return encode_list([
            struct.pack("<2i", RACE_IDS.index(building["baseRace"]), building["baseJob"])
            + encode_move(*building["smoke"])
            for building in self.race["buildings"] if "smoke" in building])

    def _encode_worker_routes(self):
        routes = []
        for building in self.race["buildings"]:
            if "workerRoutes" in building:
                original_routes = read_worker_steps(self.settlers4_directory, building)
                routes += [encode_worker_route(building, job_name, steps)
                           for job_name, steps in original_routes.items()]
        return encode_list(routes)

    def encode_building_with_cache(self, building_index, first_image_number):
        """Encoding takes most of the time, so a building is only encoded again after a change."""
        cache_key = hash_inputs(self.race, building_index, first_image_number)
        cache_path = os.path.join(CACHE_DIRECTORY, cache_key)
        if os.path.exists(cache_path):
            with open(cache_path, "rb") as cache_file:
                return pickle.load(cache_file)
        records = self.encode_building(building_index, first_image_number)
        os.makedirs(CACHE_DIRECTORY, exist_ok=True)
        with open(cache_path, "wb") as cache_file:
            pickle.dump(records, cache_file)
        return records

    def encode_building(self, building_index, first_image_number):
        """Every building has its own palette, stored at the building's index."""
        building = self.race["buildings"][building_index]
        original_numbers = self._read_original_image_numbers(building)
        pictures = get_pictures(building)
        placed_images = self.create_layer_images(building)
        palette = create_palette([placed.image for placed in placed_images])
        matcher = PaletteMatcher(palette)
        records = {}
        for image_number, (key, placed) in enumerate(zip(pictures, placed_images), first_image_number):
            records[original_numbers[key]] = (building_index, encode_image(placed, matcher, image_number))
        for layer, shared_layer in get_copied_layers(building):
            records[original_numbers[layer, 0]] = records[original_numbers[shared_layer, 0]]
        # Pieces of the original building, such as its fires and doors, must not show on the custom one.
        for number in original_numbers.values():
            records.setdefault(number, (HIDDEN_PALETTE_INDEX, b""))
        images = [encode_image_record(number, *record) for number, record in records.items()]
        placements = self._encode_placements(building, original_numbers)
        records = BuildingRecords(encode_palette(palette), images, placements, placed_images)
        if "interfacePictures" in building:
            self._add_interface_pictures(records, building_index, dict(zip(pictures, placed_images)))
        return records

    def _add_interface_pictures(self, records, building_index, placed_images):
        """These pictures have their own palette, stored after those of all buildings."""
        originals = Settlers4InterfaceFile(self.settlers4_directory, self.race["interfaceGraphicsFile"])
        interface = self.race["buildings"][building_index]["interfacePictures"]
        pictures = create_interface_pictures(placed_images, (FINISHED_LAYER, 0), (CONSTRUCTION_LAYER, 0), interface,
                                             originals)
        palette_index = len(self.race["buildings"]) + building_index
        records.interface_palette, records.interface_images = encode_interface_pictures(pictures, palette_index)
        records.preview_images += [PlacedImage(picture, 0, 0) for _, picture in pictures]

    def create_layer_images(self, building):
        pictures = get_pictures(building)
        source_images = [self._read_layer(building, layer) for layer in pictures.values()]
        scaled_images = scale_to_common_canvas(source_images, building.get("scale", self.race["scale"]))
        placed_images = [move_image(placed, building.get("offset", (0, 0))) for placed in scaled_images]
        fill_wall_gaps(pictures, dict(zip(pictures, placed_images)))
        for part in building.get("movedParts", []):
            placed_images = [move_part(placed, part["area"], part["distance"]) for placed in placed_images]
        return placed_images

    def _encode_placements(self, building, original_numbers):
        """Every layer that can be the finished main image needs the same placement."""
        if "flag" not in building:
            return []
        finished_layers = [FINISHED_LAYER] + [layer for layer, shared_layer in get_copied_layers(building)
                                              if shared_layer == FINISHED_LAYER]
        placement = self._encode_placement(building)
        return [struct.pack("<I", original_numbers[layer, 0]) + placement for layer in finished_layers]

    def _encode_placement(self, building):
        original = read_building_info(self.settlers4_directory, building)
        original_soldiers = [read_offset(settler) for settler in original.iter("settler")]
        soldiers = building.get("soldiers", [])
        if len(original_soldiers) != len(soldiers):
            raise ValueError(f"{building['name']} needs {len(original_soldiers)} soldier positions")
        record = encode_move(read_offset(original.find("miniflag")), building["flag"])
        record += struct.pack("<I", len(original_soldiers))
        return record + b"".join(map(encode_move, original_soldiers, soldiers))

    def _read_layer(self, building, layer):
        if "parts" in layer:
            return self.composed_pictures.compose(layer["parts"])
        sequence_index = layer.get("sourceSequence", building.get("sourceSequence"))
        sprite = read_placed_image(self.sprites, sequence_index, layer["spriteFrame"])
        if "removedArea" in layer:
            cover_area_with_neighbour(sprite, layer["removedArea"], layer["removedAreaShift"])
        if "extraSpriteFrame" in layer:
            extra = read_placed_image(self.sprites, sequence_index, layer["extraSpriteFrame"])
            sprite = draw_above(extra, sprite)
        if "shadowFrame" in layer:
            sprite = draw_above(sprite, read_placed_image(self.shadows, sequence_index, layer["shadowFrame"]))
        return tint(sprite, layer["tint"]) if "tint" in layer else sprite

    def _read_original_image_numbers(self, building):
        """Image numbers keyed by layer and animation frame."""
        graphics = Settlers4GraphicsFile(self.settlers4_directory, building["baseGraphicsFile"])
        return {(layer, index): read_image_number(graphics, frame)
                for layer, direction in enumerate(graphics.get_direction_indexes(building["baseJob"]))
                if graphics.direction_offsets[direction]
                for index, frame in enumerate(graphics.get_frame_indexes(direction))
                if graphics.frame_offsets[frame]}


def read_image_number(graphics, frame_index):
    number_offset = graphics.frame_offsets[frame_index] + LARGE_FRAME_HEADER_SIZE - 2
    return struct.unpack_from("<H", graphics.frame_data, number_offset)[0]


def read_race(race_path):
    with open(race_path, encoding="utf-8") as race_file:
        race = json.load(race_file)
    race["directory"] = os.path.dirname(race_path)
    with open(os.path.join(os.path.dirname(race_path), race["unitsFile"]), encoding="utf-8") as units_file:
        race["units"] = json.load(units_file)
    with open(os.path.join(os.path.dirname(race_path), race["soundsFile"]), encoding="utf-8") as sounds_file:
        race["sounds"] = json.load(sounds_file)
    return race


def main():
    race_path, settlers3_directory, settlers4_directory, pack_path, preview_path = sys.argv[1:]
    builder = RacePackBuilder(read_race(race_path), settlers3_directory, settlers4_directory)
    pack = builder.build()
    with open(pack_path, "wb") as pack_file:
        pack_file.write(pack)
    save_preview(builder.preview_images, preview_path)


def save_preview(placed_images, path):
    preview = RgbaImage(sum(p.image.width for p in placed_images), max(p.image.height for p in placed_images),
                        (70, 110, 60, OPAQUE))
    left = 0
    for placed in placed_images:
        preview.draw_image(placed.image, left, 0)
        left += placed.image.width
    preview.save(path)


if __name__ == "__main__":
    main()
