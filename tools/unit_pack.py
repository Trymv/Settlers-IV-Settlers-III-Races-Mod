"""The part of a race pack with settlers, ships and siege engines.

Layout: palette count, palettes of 8 x 256 RGB565 colours; picture count, and per picture: palette index, size, data;
then the number of replaced originals, and per original: its number and the index of its new picture.
"""
import hashlib
import json
import os
import pickle
import struct
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
import color_palettes
from progress import map_with_progress
from settlers4_graphics import Settlers4GraphicsFile
from unit_pictures import (SHADOW, Sprite, SpriteFile, choose_frame, encode_large_picture, encode_small_picture,
                           find_visible_area, get_options, scale_sprite)
from unit_styles import draw_with_style

CACHE_DIRECTORY = os.path.join("build", "unit_cache")
CACHE_KEY_LENGTH = 16
TOOL_FILES = ("unit_pack.py", "unit_pictures.py", "unit_styles.py", "placed_image.py", "color_palettes.py",
              "settlers3_graphics.py", "settlers4_graphics.py")
# The places after these belong to the player's colour.
MAX_UNIT_COLOR_COUNT = 190
VEHICLE_FILE_OFFSET = 10
OFFSET_STEP = 2
# Where the bow of a ship points on the screen, for the directions of Settlers IV.
BOW_DIRECTIONS = ((1, 0), (0.75, 0.5), (-0.75, 0.5), (-1, 0), (-0.75, -0.5), (0.75, -0.5))
DECK_HEIGHT = 6


class UnitGroup:
    """Pictures that share a palette, with the original pictures that each of them replaces."""

    def __init__(self, key):
        self.key = key
        self.originals = {}

    def add(self, picture_key, original_number):
        self.originals.setdefault(picture_key, []).append(original_number)


class EncodedGroup:
    def __init__(self, palette, pictures):
        self.palette = palette
        self.pictures = pictures


def read_picture_number(graphics, frame_index):
    """Small pictures have a long number, large ones a short one."""
    offset = graphics.frame_offsets[frame_index]
    if graphics.read_frame_header(frame_index)[5] - offset == 8:
        return struct.unpack_from("<I", graphics.frame_data, offset + 4)[0]
    return struct.unpack_from("<H", graphics.frame_data, offset + 10)[0]


def get_animation_frames(graphics, job):
    """Tuples of direction, place in the animation, frame count and frame."""
    for direction, direction_index in enumerate(graphics.get_direction_indexes(job)):
        if graphics.direction_offsets[direction_index]:
            frames = graphics.get_frame_indexes(direction_index)
            for index, frame in enumerate(frames):
                yield direction, index, len(frames), frame


class SettlerGroupFinder:
    """Collects which Settlers III picture replaces which settler."""

    def __init__(self, units, settlers3_directory, graphics):
        self.units = units
        self.graphics = graphics
        self.directory = settlers3_directory
        self.sprite_files = {}
        self.groups = {}

    def get_sprites(self, file_number):
        if file_number not in self.sprite_files:
            self.sprite_files[file_number] = SpriteFile(self.directory, file_number)
        return self.sprite_files[file_number]

    def find(self):
        for job, animation in self.units["animations"].items():
            self._add_animation(int(job), animation)
        return list(self.groups.values())

    def _add_animation(self, job, animation):
        options = get_options(animation)
        file_number = animation[1]
        for direction, index, count, frame in get_animation_frames(self.graphics, job):
            sequence, source_frame = choose_frame(animation, self.get_sprites(file_number), direction, index, count)
            offset = self._get_offset(options, frame)
            group_key = ("settler", file_number, sequence, json.dumps(options.get("style"), sort_keys=True))
            group = self.groups.setdefault(group_key, UnitGroup(group_key))
            group.add((source_frame, offset), read_picture_number(self.graphics, frame))

    def _get_offset(self, options, frame):
        if "follow" not in options:
            return 0, 0
        area = find_visible_area(self.graphics, frame)
        # Rounded, so that more frames can share a picture.
        return None if area is None else tuple(value // OFFSET_STEP * OFFSET_STEP for value in area)


def find_vehicle_groups(units, graphics):
    groups = []
    for number, vehicle in enumerate(units["vehicles"]):
        group = UnitGroup(("vehicle", number))
        for job, directions in vehicle["jobs"].items():
            for direction, index, count, frame in get_animation_frames(graphics, int(job)):
                chosen = directions[direction] if len(directions) == 6 else directions[index]
                step = index if vehicle.keys() & {"animatedParts", "turningParts"} else 0
                type_offset = graphics.frame_offsets[frame] + 8
                type_and_flags = struct.unpack_from("<H", graphics.frame_data, type_offset)[0]
                group.add((chosen, step, type_and_flags), read_picture_number(graphics, frame))
        groups.append(group)
    return groups


def create_settler_sprite(sprites, key, picture_key, scale):
    _, _, sequence, style_text = key
    style = json.loads(style_text)
    frame, offset = picture_key
    if offset is None:
        return create_hidden_sprite()
    if style is not None:
        return draw_with_style(style, sprites, sequence, frame, scale)
    sprite = scale_sprite(sprites.read_sprite(sequence, frame), scale)
    if offset == (0, 0):
        return sprite
    moved = Sprite()
    moved.draw(sprite, offset)
    return moved


def create_hidden_sprite():
    """The game expects a picture, so a settler inside a mine becomes one shadow pixel."""
    hidden = Sprite()
    hidden.pixels[0, 0] = SHADOW
    return hidden


@lru_cache
def open_sprite_file(directory, file_number):
    return SpriteFile(directory, file_number)


def create_vehicle_sprite(directory, vehicle, picture_key):
    """Settlers III draws ships and catapults in several parts."""
    direction, step, _ = picture_key
    settlers3_direction = (direction + 4) % 6
    sprite = Sprite()
    for file_number, sequence, *distance_to_bow in vehicle["parts"]:
        part = open_sprite_file(directory, file_number).read_sprite(sequence, settlers3_direction)
        sprite.draw(part, get_deck_offset(direction, *distance_to_bow))
    for file_number, sequence, frames in vehicle.get("turningParts", []):
        sprite.draw(open_sprite_file(directory, file_number).read_sprite(sequence, settlers3_direction * frames + step))
    for file_number, sequence, frames in vehicle.get("animatedParts", []):
        sprite.draw(open_sprite_file(directory, file_number).read_sprite(sequence + settlers3_direction,
                                                                   min(step, frames - 1)))
    return scale_sprite(sprite, vehicle["scale"])


def get_deck_offset(direction, distance_to_bow=0):
    way_x, way_y = BOW_DIRECTIONS[direction]
    return round(way_x * distance_to_bow), round(way_y * distance_to_bow) - (DECK_HEIGHT if distance_to_bow else 0)


def create_unit_palette(sprites):
    colors = Counter()
    for sprite in sprites:
        colors.update(color for color in sprite.pixels.values() if isinstance(color, tuple))
    return color_palettes.create_palette_from_colors(colors, MAX_UNIT_COLOR_COUNT) if colors else [(0, 0, 0)]


def encode_group(task):
    """Runs in a worker process."""
    units, directory, key, picture_keys, first_number = task
    cache_path = os.path.join(CACHE_DIRECTORY, hash_task(units, key, picture_keys, first_number))
    if os.path.exists(cache_path):
        with open(cache_path, "rb") as cache_file:
            return pickle.load(cache_file)
    if key[0] == "vehicle":
        vehicle = units["vehicles"][key[1]]
        sprites = [create_vehicle_sprite(directory, vehicle, picture_key) for picture_key in picture_keys]
    else:
        sprite_file = open_sprite_file(directory, key[1])
        sprites = [create_settler_sprite(sprite_file, key, picture_key, units["scale"]) for picture_key in picture_keys]
    encoded = encode_sprites(sprites, key, picture_keys, first_number)
    os.makedirs(CACHE_DIRECTORY, exist_ok=True)
    with open(cache_path, "wb") as cache_file:
        pickle.dump(encoded, cache_file)
    return encoded


def encode_sprites(sprites, key, picture_keys, first_number):
    palette = create_unit_palette(sprites)
    matcher = color_palettes.PaletteMatcher(palette)
    pictures = []
    for number, (picture_key, sprite) in enumerate(zip(picture_keys, sprites), first_number):
        if key[0] == "vehicle":
            pictures.append(encode_large_picture(sprite, matcher, color_palettes.encode_row, number, picture_key[2]))
        else:
            pictures.append(encode_small_picture(sprite, matcher, color_palettes.encode_row, number))
    return EncodedGroup(color_palettes.encode_player_palette(palette), pictures)


def hash_task(units, key, picture_keys, first_number):
    settings = units["vehicles"][key[1]] if key[0] == "vehicle" else units["scale"]
    content = json.dumps([settings, key, picture_keys, first_number]).encode()
    for file_name in TOOL_FILES:
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), file_name), "rb") as tool_file:
            content += tool_file.read()
    return hashlib.sha256(content).hexdigest()[:CACHE_KEY_LENGTH]


def create_tasks(units, directory, groups):
    next_numbers = {"settler": units["firstImageNumber"], "vehicle": units["firstVehicleImageNumber"]}
    tasks = []
    for group in groups:
        kind = group.key[0]
        tasks.append((units, directory, group.key, list(group.originals), next_numbers[kind]))
        next_numbers[kind] += len(group.originals)
    if next_numbers["vehicle"] > units["lastVehicleImageNumber"]:
        raise ValueError("too many ship pictures for the free picture numbers")
    return tasks


def encode_units(units, settlers3_directory, settlers4_directory, worker_count):
    settlers = Settlers4GraphicsFile(settlers4_directory, units["settlersGraphicsFile"])
    vehicles = Settlers4GraphicsFile(settlers4_directory, units["settlersGraphicsFile"] + VEHICLE_FILE_OFFSET)
    groups = SettlerGroupFinder(units, settlers3_directory, settlers).find() + find_vehicle_groups(units, vehicles)
    with ProcessPoolExecutor(worker_count) as executor:
        encoded_groups = map_with_progress(executor, "Units", encode_group,
                                           list(create_tasks(units, settlers3_directory, groups)))
    pictures, replaced = [], []
    for palette_index, (group, encoded) in enumerate(zip(groups, encoded_groups)):
        for originals, data in zip(group.originals.values(), encoded.pictures):
            replaced += [struct.pack("<2I", original, len(pictures)) for original in originals]
            pictures.append(struct.pack("<iI", palette_index, len(data)) + data)
    return b"".join(struct.pack("<I", len(records)) + b"".join(records)
                    for records in ([encoded.palette for encoded in encoded_groups], pictures, replaced))
