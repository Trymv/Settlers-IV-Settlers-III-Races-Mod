"""Symbols of the Egyptian spells for the priest's menu, drawn from simple shapes."""
import math
from interface_pictures import is_in_bracket
from placed_image import OPAQUE
from png_image import RgbaImage
from unit_styles import BRONZE, GOLD, LAPIS, pick_from_ramp

# Every pixel is the average of this many points in each direction.
POINTS_PER_PIXEL = 4
OUTLINE = (22, 14, 8)
LINEN = ((58, 50, 38), (142, 128, 100), (206, 194, 160), (246, 240, 220))
WATER = ((6, 30, 80), (20, 90, 180), (70, 170, 230), (220, 250, 255))
WHEAT = ((90, 50, 4), (190, 130, 20), (240, 200, 70), (255, 244, 170))
FIRE = ((150, 20, 0), (230, 80, 0), (255, 170, 20), (255, 240, 150))


def get_distance_to_line(x, y, start, end):
    length_x, length_y = end[0] - start[0], end[1] - start[1]
    share = ((x - start[0]) * length_x + (y - start[1]) * length_y) / (length_x ** 2 + length_y ** 2)
    share = min(max(share, 0), 1)
    return math.hypot(x - start[0] - share * length_x, y - start[1] - share * length_y)


def draw_sun(x, y):
    """The sun disc of Ra, with rays that become narrow towards the end."""
    distance = math.hypot(x, y)
    if distance < 7.5:
        return pick_from_ramp(GOLD, 0.95 - 0.055 * math.hypot(x + 2.5, y + 2.5))
    angle = math.atan2(y, x) / math.pi * 8
    is_long = round(angle) % 2 == 0
    end = 16 if is_long else 12.5
    width = 0.42 * (end - distance) / (end - 8)
    if 8.8 < distance < end and abs(angle - round(angle)) < width:
        return pick_from_ramp(FIRE, 1.1 - (distance - 8) / 9)
    return None


def draw_eye(x, y):
    """The eye of Horus: brow, eye, the mark below it and the curl."""
    lid = 6.2 - 0.034 * x * x
    if math.hypot(x + 0.5, y + 1) < 4:
        return (12, 10, 20) if math.hypot(x + 0.5, y + 1) < 2.2 else pick_from_ramp(LAPIS, 0.75)
    if abs(y + 1) < lid - 1.9 and abs(x) < 11.5:
        return 236, 232, 214
    if abs(y + 1) < lid and abs(x) < 14:
        return pick_from_ramp(GOLD, 0.62 - 0.03 * y)
    brow = -9.5 + 0.022 * (x + 2) ** 2
    if abs(y - brow) < 1.7 and -15 < x < 17:
        return pick_from_ramp(GOLD, 0.7 - 0.12 * (y - brow))
    if x > 11 and abs(y + 1) < 1.3 and x < 18:
        return pick_from_ramp(GOLD, 0.6)
    if get_distance_to_line(x, y, (-4, 4), (-6.5, 13)) < 1.5:
        return pick_from_ramp(GOLD, 0.55)
    curl = get_distance_to_line(x, y, (1, 4), (9, 11))
    ring = abs(math.hypot(x - 11, y - 8.8) - 3)
    return pick_from_ramp(GOLD, 0.55) if curl < 1.3 or (ring < 1.1 and x > 8.5) else None


def draw_mummy(x, y):
    """Head and shoulders in linen bands, with glowing eyes."""
    is_head = (x / 7.2) ** 2 + ((y + 5) / 9) ** 2 < 1
    is_body = y > 2 and abs(x) < min(14, 5 + 2.2 * (y - 1)) and y < 15
    if not (is_head or is_body):
        return None
    if is_head and abs(y + 5.5) < 1.9:
        is_eye = min(math.hypot(x - 2.8, y + 5.5), math.hypot(x + 2.8, y + 5.5)) < 1.5
        return (255, 176, 30) if is_eye else (26, 18, 14)
    slope = 0.35 if is_head else -0.45
    band = (y + slope * x + (4 * abs(x) / 14 if is_body else 0)) / 3.2
    edge = band - math.floor(band)
    side = x / (7.5 if is_head else 14)
    return pick_from_ramp(LINEN, 0.2 if edge < 0.2 else 0.95 - 0.35 * abs(side + 0.3) - 0.25 * edge)


def draw_flood(x, y):
    """Ears of wheat above the waves of the Nile."""
    for wave in range(3):
        top = 4 + 3.8 * wave + 1.3 * math.sin((x + 5 * wave) * 0.62)
        if top < y < top + 3.9 and abs(x) < 19 - 1.5 * abs(wave - 1):
            return pick_from_ramp(WATER, 0.98 if y < top + 1 else 0.62 - 0.12 * (y - top))
    for stem, lean in ((-9, -0.22), (0, 0), (9, 0.22)):
        middle = stem + lean * (4 - y)
        if -5 < y < 6 and abs(x - middle) < 0.8:
            return pick_from_ramp(WHEAT, 0.35)
        grain = (y + 15.5) / 2.6
        width = 2.7 * (0.55 + 0.45 * math.sin((grain - math.floor(grain)) * math.pi))
        if -15.5 < y < -4 and abs(x - middle) < width * min(1, (y + 16.5) / 4):
            return pick_from_ramp(WHEAT, 0.85 - 0.13 * (x - middle) - 0.25 * (grain - math.floor(grain)))
    return None


SHAPES = {"sun": draw_sun, "eye": draw_eye, "mummy": draw_mummy, "flood": draw_flood}


def draw_symbol(shape, width, height):
    symbol = RgbaImage(width, height)
    for y in range(height):
        for x in range(width):
            points = [shape(x + (column + 0.5) / POINTS_PER_PIXEL - width / 2,
                            y + (row + 0.5) / POINTS_PER_PIXEL - height / 2)
                      for row in range(POINTS_PER_PIXEL) for column in range(POINTS_PER_PIXEL)]
            visible = [point for point in points if point is not None]
            if 4 * len(visible) >= len(points):
                # Points beside the shape count as its outline.
                blend = visible + [OUTLINE] * (len(points) - len(visible))
                symbol.set_pixel(x, y, (*[sum(channel) // len(blend) for channel in zip(*blend)], OPAQUE))
    return add_outline(symbol)


def add_outline(symbol):
    outlined = RgbaImage(symbol.width, symbol.height)
    for offset in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1)):
        for y in range(symbol.height):
            for x in range(symbol.width):
                if symbol.get_pixel(x, y)[3] == OPAQUE:
                    outlined.set_pixel(x + offset[0], y + offset[1], (*OUTLINE, OPAQUE))
    outlined.draw_image(symbol, 0, 0)
    return outlined


def is_golden(color):
    return color[3] == OPAQUE and color[0] > 90 and color[0] >= color[1] > color[2] + 20


def create_spell_icons(priest_spells, bracket_picture, originals):
    """Pairs of (picture index, picture); the selected one gets the golden brackets of another symbol."""
    icons = []
    brackets = originals.read_picture(bracket_picture)
    for spell in priest_spells:
        original = originals.read_picture(spell["symbol"])
        symbol = draw_symbol(SHAPES[spell["shape"]], original.width, original.height)
        icons.append((spell["symbol"], symbol))
        selected = RgbaImage(original.width, original.height)
        selected.draw_image(symbol, 0, 0)
        for y in range(brackets.height):
            for x in range(brackets.width):
                if is_in_bracket(x, y, brackets) and is_golden(brackets.get_pixel(x, y)):
                    selected.set_pixel(x, y, brackets.get_pixel(x, y))
        icons.append((spell["selectedSymbol"], selected))
    return icons
