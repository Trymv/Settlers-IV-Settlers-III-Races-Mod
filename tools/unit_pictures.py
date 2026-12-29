"""Pictures of settlers, soldiers, ships and siege engines of a custom race, made from Settlers III graphics.

The race's unit file maps every animation of Settlers IV to Settlers III sequences. An animation is a list:
the kind, the number of the Settlers III graphics file, and the sequences:
  "loop"    one sequence with the frames of all six directions
  "six"     six sequences, the first of which is given, one for each direction
  "single"  one sequence for all directions
  "sides"   two sequences: for settlers facing left and right
  "bend"    a sequence of bending down empty-handed and one of bending with goods, each with all directions
  "bendSides"  empty left, empty right, with goods left, with goods right
Options follow in an object: "follow" keeps the settler where the original one is.
"""
import glob
import math
import os
import struct
from settlers3_graphics import Settlers3GraphicsFile, Settlers3ShadowFile, Settlers3TorsoFile
from placed_image import MIN_TOTAL_WEIGHT, OVERSHOOT, get_cubic_weights

DIRECTION_COUNT = 6
# Settlers III counts its directions from the lower left, Settlers IV from the right; both go clockwise.
SETTLERS3_DIRECTION_SHIFT = 4
RIGHT_FACING_DIRECTIONS = (0, 1, 5)
OPAQUE = 255
TRANSPARENT = 0
SHADOW = -1
# The renderer puts the 32 shades of the player's colour into these places of every palette.
FIRST_PLAYER_COLOR_INDEX = 192
PLAYER_SHADE_COUNT = 32
# Brightness values above the maximum mark a few pixels at the edge of the clothes.
EDGE_BRIGHTNESS = 12
PICTURE_MARGIN = 1
# The game recognizes small pictures by a first word that is too large for a width.
MIN_PICTURE_HEIGHT = 6
# Settlers IV shows five or six bits for each colour.
COLOR_STEP = 4
MIN_VISIBLE_PIXELS = 60


class Sprite:
    """Pixels keyed by their position relative to the map point: a colour, SHADOW or a player shade."""

    def __init__(self):
        self.pixels = {}

    def draw(self, other, offset=(0, 0)):
        for (x, y), color in other.pixels.items():
            position = (x + offset[0], y + offset[1])
            if color != SHADOW or position not in self.pixels:
                self.pixels[position] = color

    def get_bounds(self):
        columns = [x for x, _ in self.pixels]
        rows = [y for _, y in self.pixels]
        return min(columns), min(rows), max(columns) + 1, max(rows) + 1


class PlayerShade:
    def __init__(self, brightness):
        self.brightness = brightness

    def __eq__(self, other):
        return isinstance(other, PlayerShade) and other.brightness == self.brightness

    def __hash__(self):
        return hash(("shade", self.brightness))


class RawTorsoFile(Settlers3TorsoFile):
    def _read_run_colors(self, position, run_length):
        values = self.data[position:position + run_length]
        return [(value, 0, 0, OPAQUE) for value in values], position + run_length


class SpriteFile:
    """One Settlers III graphics file with its bodies, clothes and shadows."""

    def __init__(self, directory, file_number):
        path = glob.glob(os.path.join(directory, f"?iedler3_{file_number:02}.f8007e01f.dat"))[0]
        self.bodies = Settlers3GraphicsFile(path)
        self.clothes = RawTorsoFile(path)
        self.shadows = Settlers3ShadowFile(path)

    def get_frame_count(self, sequence):
        return len(self.bodies.read_frame_offsets(sequence))

    def read_sprite(self, sequence, frame):
        sprite = Sprite()
        self._add_layer(sprite, self.shadows, sequence, frame, lambda _: SHADOW)
        self._add_layer(sprite, self.bodies, sequence, frame, lambda color: color[:3])
        self._add_layer(sprite, self.clothes, sequence, frame, get_player_shade)
        return sprite

    def _add_layer(self, sprite, layer_file, sequence, frame, convert):
        # Files with pictures that have no clothes or shadows leave those out at the start of the list.
        skipped = len(self.bodies.sequence_offsets) - len(layer_file.sequence_offsets)
        layer_sequence = sequence - skipped
        if self._has_partial_shadows(layer_file):
            layer_sequence = sequence - self._get_first_clothed_sequence()
        if not 0 <= layer_sequence < len(layer_file.sequence_offsets):
            return
        offsets = layer_file.read_frame_offsets(layer_sequence)
        if frame < len(offsets):
            add_image(sprite, layer_file, offsets[frame], convert)

    def _has_partial_shadows(self, layer_file):
        return layer_file is self.shadows and len(self.shadows.sequence_offsets) < len(self.bodies.sequence_offsets)

    def _get_first_clothed_sequence(self):
        return len(self.bodies.sequence_offsets) - len(self.clothes.sequence_offsets)


def add_image(sprite, layer_file, frame_offset, convert):
    image = layer_file.read_frame(frame_offset)
    _, _, left, top = layer_file.read_frame_header(frame_offset)
    for y in range(image.height):
        for x in range(image.width):
            color = image.get_pixel(x, y)
            if color[3] != TRANSPARENT:
                sprite.pixels[left + x, top + y] = convert(color)


def get_player_shade(color):
    return PlayerShade(color[0] if color[0] < PLAYER_SHADE_COUNT else EDGE_BRIGHTNESS)


def scale_sprite(sprite, scale):
    """Blends pixels of the same kind only, so that edges keep clean colours."""
    if not sprite.pixels:
        return sprite
    left, top, right, bottom = (int(value * scale) for value in sprite.get_bounds())
    scaled = Sprite()
    for y in range(top - 1, bottom + 2):
        for x in range(left - 1, right + 2):
            color = sample_sprite(sprite.pixels, x / scale, y / scale)
            if color is not None:
                scaled.pixels[x, y] = color
    return scaled


def get_kind(color):
    if color is None or color == SHADOW:
        return color
    return "shade" if isinstance(color, PlayerShade) else "color"


def get_brightness(color):
    """From 0 to 1; shadows and shades of the player's colour count as dark."""
    return (0.3 * color[0] + 0.59 * color[1] + 0.11 * color[2]) / OPAQUE if isinstance(color, tuple) else 0


def sample_sprite(pixels, x, y):
    base_x, base_y = math.floor(x), math.floor(y)
    part_x, part_y = x - base_x, y - base_y
    neighbours = ((pixels.get((base_x, base_y)), (1 - part_x) * (1 - part_y)),
                  (pixels.get((base_x + 1, base_y)), part_x * (1 - part_y)),
                  (pixels.get((base_x, base_y + 1)), (1 - part_x) * part_y),
                  (pixels.get((base_x + 1, base_y + 1)), part_x * part_y))
    weights = {}
    for color, weight in neighbours:
        kind = get_kind(color)
        weights[kind] = weights.get(kind, 0) + weight
    kind = max(weights, key=weights.get)
    if kind is None or kind == SHADOW:
        return kind
    nearest = [get_channels(color) for color, _ in neighbours if get_kind(color) == kind]
    channels = blend_sharply(pixels, (base_x, base_y), (part_x, part_y), kind)
    limited = [min(max(value, min(near) - OVERSHOOT), max(near) + OVERSHOOT)
               for value, near in zip(channels, zip(*nearest))]
    if kind == "shade":
        return PlayerShade(min(PLAYER_SHADE_COUNT - 1, max(0, round(limited[0]))))
    return tuple(round_channel(value) for value in limited)


def get_channels(color):
    return (color.brightness,) if isinstance(color, PlayerShade) else color


def blend_sharply(pixels, base, parts, kind):
    weights_x, weights_y = map(get_cubic_weights, parts)
    total, sums = 0, [0, 0, 0]
    for row, weight_y in enumerate(weights_y, base[1] - 1):
        for column, weight_x in enumerate(weights_x, base[0] - 1):
            color = pixels.get((column, row))
            if get_kind(color) == kind:
                weight = weight_x * weight_y
                total += weight
                for channel, value in enumerate(get_channels(color)):
                    sums[channel] += value * weight
    # Close to an edge the remaining weights can cancel each other out; the limits handle that.
    total = total if abs(total) > MIN_TOTAL_WEIGHT else 1
    return [value / total for value in sums[:1 if kind == "shade" else 3]]


def round_channel(value):
    return min(OPAQUE, max(0, int(value / COLOR_STEP + 0.5) * COLOR_STEP))


def get_settlers3_direction(direction):
    return (direction + SETTLERS3_DIRECTION_SHIFT) % DIRECTION_COUNT


def scale_index(index, count, new_count):
    return min(new_count - 1, index * new_count // max(1, count))


def get_loop_index(index, count, new_count):
    """The walks of Settlers IV end with a repeated first frame."""
    return index % new_count if count == new_count + 1 else scale_index(index, count, new_count)


def get_bend_index(index, count, new_count):
    """Goes down and up again, while Settlers III plays the same frames backwards."""
    progress = index / max(1, count - 1)
    return round((1 - abs(1 - 2 * progress)) * (new_count - 1))


def choose_frame(animation, sprites, direction, index, count):
    """The Settlers III sequence and frame for one frame of a Settlers IV animation."""
    kind, _, *sequences = [part for part in animation if not isinstance(part, dict)]
    is_right = direction in RIGHT_FACING_DIRECTIONS
    is_second_half = index * 2 >= count
    if kind == "six":
        sequence = sequences[0] + get_settlers3_direction(direction)
        return sequence, get_loop_index(index, count, sprites.get_frame_count(sequence))
    if kind == "single":
        first, frame_count = get_options(animation).get("frames", (0, sprites.get_frame_count(sequences[0])))
        return sequences[0], first + scale_index(index, count, frame_count)
    if kind == "sides":
        return sequences[is_right], scale_index(index, count, sprites.get_frame_count(sequences[is_right]))
    if kind == "bendSides":
        sequence = sequences[is_right + 2 * is_second_half]
        return sequence, get_bend_index(index, count, sprites.get_frame_count(sequence))
    sequence = sequences[is_second_half] if kind == "bend" else sequences[0]
    frames = sprites.get_frame_count(sequence) // DIRECTION_COUNT
    get_index = get_bend_index if kind == "bend" else get_loop_index
    return sequence, get_settlers3_direction(direction) * frames + get_index(index, count, frames)


def get_options(animation):
    return animation[-1] if isinstance(animation[-1], dict) else {}


def create_palette_index_lookup(matcher):
    def find_index(color):
        if isinstance(color, PlayerShade):
            return FIRST_PLAYER_COLOR_INDEX + color.brightness
        return 1 if color == SHADOW else matcher.find_index(color)
    return find_index


def get_index_rows(sprite, find_index):
    """Rows of palette indexes with an empty last row, and the map point's place inside them."""
    left, top, right, bottom = sprite.get_bounds()
    # The map point has to lie inside the picture, because its place is stored without a sign.
    left, top = min(left, 0) - PICTURE_MARGIN, min(top, 0) - PICTURE_MARGIN
    right, bottom = max(right, 1) + PICTURE_MARGIN, max(bottom, 1) + PICTURE_MARGIN
    bottom = max(bottom, top + MIN_PICTURE_HEIGHT)
    rows = [[find_index(sprite.pixels[x, y]) if (x, y) in sprite.pixels else 0 for x in range(left, right)]
            for y in range(top, bottom)]
    return rows, -left, -top


def encode_small_picture(sprite, matcher, encode_row, number):
    rows, left, top = get_index_rows(sprite, create_palette_index_lookup(matcher))
    header = struct.pack("<4BI", len(rows[0]), len(rows), left, top, number)
    return header + b"".join(map(encode_row, rows)) + b"\x01\x00"


def encode_large_picture(sprite, matcher, encode_row, number, type_and_flags):
    rows, left, top = get_index_rows(sprite, create_palette_index_lookup(matcher))
    header = struct.pack("<6H", len(rows[0]), len(rows), left, top, type_and_flags, number)
    return header + b"".join(map(encode_row, rows[:-1])) + b"\x01\x00"


def find_visible_area(graphics, frame_index):
    """The middle of the lower edge of an original picture without its shadow, or None for hidden settlers."""
    image = graphics.read_frame(frame_index, 1)
    _, _, left, top = graphics.read_frame_header(frame_index)[:4]
    visible = [(x, y) for y in range(image.height) for x in range(image.width) if image.get_pixel(x, y)[3] == OPAQUE]
    if len(visible) < MIN_VISIBLE_PIXELS:
        return None
    columns = sorted(x for x, _ in visible)
    return columns[len(columns) // 2] - left, max(y for _, y in visible) - top
