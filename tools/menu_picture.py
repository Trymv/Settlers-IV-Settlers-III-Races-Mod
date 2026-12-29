"""The symbol of a race for the menu where every player chooses one."""
import glob
import os
from collections import deque
from placed_image import OPAQUE
from png_image import RgbaImage
from settlers3_graphics import SHADOW_COLOR, Settlers3GraphicsFile

# All symbols in the menu have this size, with the shadow to the lower right.
SYMBOL_WIDTH = 30
SYMBOL_HEIGHT = 24
SHADOW_OFFSET = 1
OUTLINE_WIDTH = 1
OUTLINE_COLOR = (15, 12, 8, OPAQUE)
# Settlers III shows its symbols on dark blue buttons.
MAX_BUTTON_RED = 95
MIN_BUTTON_BLUE_EXCESS = 4
FRAME_WIDTH = 3
MAX_FRAME_BRIGHTNESS = 60


def create_menu_symbol(settlers3_directory, source):
    path = glob.glob(os.path.join(settlers3_directory, source["file"]))[0]
    graphics = Settlers3GraphicsFile(path)
    button = graphics.read_frame(graphics.read_frame_offsets(source["sequence"])[0])
    return draw_symbol(button, find_symbol_pixels(button))


def is_button(image, x, y):
    red, green, blue = image.get_pixel(x, y)[:3]
    is_background = red < MAX_BUTTON_RED and red + MIN_BUTTON_BLUE_EXCESS < blue and green < blue + MIN_BUTTON_BLUE_EXCESS
    return is_background or max(red, green, blue) < MAX_FRAME_BRIGHTNESS


def is_in_frame(image, x, y):
    return min(x, y, image.width - 1 - x, image.height - 1 - y) < FRAME_WIDTH


def spread(starts, is_allowed):
    """All places that can be reached from the starts over allowed places."""
    reached = set(starts)
    waiting = deque(reached)
    while waiting:
        x, y = waiting.popleft()
        for place in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if place not in reached and is_allowed(place):
                reached.add(place)
                waiting.append(place)
    return reached


def find_symbol_pixels(button):
    """The largest connected part that the background doesn't reach from the edge of the button."""
    everything = {(x, y) for x in range(button.width) for y in range(button.height)}
    frame = {place for place in everything if is_in_frame(button, *place)}
    rest = everything - spread(frame, lambda place: place in everything and is_button(button, *place))
    parts = []
    while rest:
        part = spread([next(iter(rest))], rest.__contains__)
        parts.append(part)
        rest -= part
    return max(parts, key=len)


def draw_symbol(button, pixels):
    left, right = min(x for x, _ in pixels), max(x for x, _ in pixels) + 1
    top, bottom = min(y for _, y in pixels), max(y for _, y in pixels) + 1
    height = SYMBOL_HEIGHT - SHADOW_OFFSET - 2 * OUTLINE_WIDTH
    scale = (bottom - top) / height
    width = round((right - left) / scale)
    start_x = (SYMBOL_WIDTH - width) // 2
    colors = {}
    for x in range(width):
        for y in range(height):
            color = average_color(button, pixels, (left + x * scale, top + y * scale), scale)
            if color is not None:
                colors[start_x + x, OUTLINE_WIDTH + y] = color
    outline = {(x + step_x, y + step_y) for x, y in colors for step_x in (-1, 0, 1) for step_y in (-1, 0, 1)}
    symbol = RgbaImage(SYMBOL_WIDTH, SYMBOL_HEIGHT)
    for x, y in outline:
        symbol.set_pixel(x + SHADOW_OFFSET, y + SHADOW_OFFSET, SHADOW_COLOR)
    for x, y in outline:
        symbol.set_pixel(x, y, colors.get((x, y), OUTLINE_COLOR))
    return symbol


def average_color(button, pixels, corner, size):
    """None where less than half of the area belongs to the symbol."""
    area = [(x, y) for x in range(int(corner[0]), max(int(corner[0]) + 1, round(corner[0] + size)))
            for y in range(int(corner[1]), max(int(corner[1]) + 1, round(corner[1] + size)))]
    colors = [button.get_pixel(*place) for place in area if place in pixels]
    if 2 * len(colors) < len(area):
        return None
    return (*(sum(color[i] for color in colors) // len(colors) for i in range(3)), OPAQUE)
