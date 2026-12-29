"""Reduces pictures to a palette and packs their rows the way Settlers IV stores them."""
import struct
from collections import Counter

OPAQUE = 255
TRANSPARENT_INDEX = 0
SHADOW_INDEX = 1
FIRST_COLOR_INDEX = 2
MAX_COLOR_COUNT = 256 - FIRST_COLOR_INDEX
MAX_RUN_LENGTH = 255
TRANSPARENT_COLOR_565 = 0xF81F
# Brightness of the four palettes, measured from the original Roman building palettes.
SHADE_LEVELS = (1.0, 0.82, 0.66, 0.41)


def get_opaque_colors(image):
    pixels = zip(*[iter(image.pixels)] * 4)
    return Counter(pixel[:3] for pixel in pixels if pixel[3] == OPAQUE)


def split_color_box(box):
    """Splits a list of (colour, count) at the median of its widest channel."""
    channel = max(range(3), key=lambda c: get_channel_range(box, c))
    ordered = sorted(box, key=lambda entry: entry[0][channel])
    half = sum(count for _, count in ordered) / 2
    split_index, running_count = 0, 0
    while running_count < half and split_index < len(ordered) - 1:
        running_count += ordered[split_index][1]
        split_index += 1
    return ordered[:split_index], ordered[split_index:]


def get_channel_range(box, channel):
    values = [color[channel] for color, _ in box]
    return max(values) - min(values)


def get_box_priority(box):
    widest_range = max(get_channel_range(box, channel) for channel in range(3))
    return widest_range * sum(count for _, count in box) ** 0.5


def average_box_color(box):
    total = sum(count for _, count in box)
    return tuple(sum(color[c] * count for color, count in box) // total for c in range(3))


def create_palette(images):
    colors = Counter()
    for image in images:
        colors.update(get_opaque_colors(image))
    return create_palette_from_colors(colors, MAX_COLOR_COUNT)


def create_palette_from_colors(colors, max_color_count):
    boxes = [list(colors.items())]
    while len(boxes) < max_color_count and max(map(get_box_priority, boxes)) > 0:
        widest_box = max(boxes, key=get_box_priority)
        boxes.remove(widest_box)
        boxes.extend(split_color_box(widest_box))
    return [average_box_color(box) for box in boxes]


class PaletteMatcher:
    def __init__(self, palette):
        self.palette = palette
        self.known_indexes = {}

    def find_index(self, color):
        if color not in self.known_indexes:
            nearest = min(range(len(self.palette)), key=lambda i: get_color_distance(color, self.palette[i]))
            self.known_indexes[color] = nearest + FIRST_COLOR_INDEX
        return self.known_indexes[color]


def get_color_distance(first, second):
    return sum((a - b) ** 2 for a, b in zip(first, second))


def encode_palette(palette):
    encoded = []
    for brightness in SHADE_LEVELS:
        level = [TRANSPARENT_COLOR_565, 0] + [encode_rgb565(color, brightness) for color in palette]
        encoded += level + [0] * (256 - len(level))
    return struct.pack("<1024H", *encoded)


def encode_player_palette(palette):
    """Every shade has a second page, whose colours the game mixes with the player's colour."""
    encoded = struct.unpack("<1024H", encode_palette(palette))
    pages = [encoded[page:page + 256] + (0,) * 256 for page in range(0, 1024, 256)]
    return struct.pack("<2048H", *(color for page in pages for color in page))


def encode_rgb565(color, brightness):
    red, green, blue = (int(channel * brightness) for channel in color)
    return (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3


def encode_row(indexes):
    encoded = bytearray()
    position = 0
    while position < len(indexes):
        index = indexes[position]
        run_length = 1
        if index <= SHADOW_INDEX:
            run_length = count_equal_values(indexes, position)
            encoded += bytes((index, run_length))
        else:
            encoded.append(index)
        position += run_length
    return encoded


def count_equal_values(values, start):
    end = start + 1
    while end < len(values) and values[end] == values[start] and end - start < MAX_RUN_LENGTH:
        end += 1
    return end - start
