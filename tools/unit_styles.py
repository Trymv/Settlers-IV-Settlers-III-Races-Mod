"""Extra artwork for the elite soldiers of a custom race: gold, capes and sceptres on top of Settlers III pictures.

A style gets the Settlers III picture in its original size, so that colours still tell what they belong to. It returns
the finished picture in the size of Settlers IV. Directions count as in Settlers III: 0 lower left, 1 left, 2 upper
left, 3 upper right, 4 right, 5 lower right.
"""
import math
from unit_pictures import DIRECTION_COUNT, SHADOW, PlayerShade, Sprite, get_brightness, scale_sprite

GOLD = ((46, 22, 0), (120, 68, 4), (206, 142, 22), (252, 206, 72), (255, 246, 190))
LAPIS = ((4, 8, 44), (14, 34, 112), (34, 80, 200), (120, 170, 255))
STEEL = ((40, 44, 58), (110, 120, 140), (196, 208, 224), (255, 255, 255))
BRONZE = ((40, 18, 4), (104, 56, 18), (176, 110, 48), (226, 170, 100))
HEALING_LIGHT = ((40, 150, 90), (120, 230, 150), (220, 255, 220))
# Shades of the player's colour from the folds to the highlights of a cape.
DARKEST_SHADE, BRIGHTEST_SHADE = 5, 27
AWAY_FROM_VIEWER = (2, 3)
UPPER_LEFT = 2
# How far the back points to the right on the screen for every direction.
BACK_SIDES = (0.45, 1, 0.5, -0.5, -1, -0.45)
FACING_SIDES = (-1, -1, -1, 1, 1, 1)
CAPE_LENGTH = 17
CAPE_FOLD_COUNT = 3.5
HEM_SHARE = 0.1
STAFF_LENGTH = 31
STAFF_HAND_SHARE = 0.55
HEAD_HEIGHT = 12
LIGHT_YELLOW_BLUE_LIMIT = 200


def pick_from_ramp(ramp, share):
    """A colour between dark and bright for a share from 0 to 1."""
    place = min(max(share, 0), 0.9999) * (len(ramp) - 1)
    index = int(place)
    part = place - index
    return tuple(round(low + (high - low) * part) for low, high in zip(ramp[index], ramp[index + 1]))


def is_color(color):
    return isinstance(color, tuple)


def is_blue(color):
    return is_color(color) and color[2] > color[0] + 15 and color[2] > color[1]


def is_gray(color):
    return is_color(color) and max(color) - min(color) <= 24 and max(color) > 50


def is_orange(color):
    return is_color(color) and color[0] > color[2] + 25 and color[0] >= color[1]


def is_dark(color):
    return is_color(color) and max(color) <= 72


def is_green(color):
    return is_color(color) and color[1] > color[2] + 15 and color[1] >= color[0] - 8


def is_spark(color):
    return is_color(color) and min(color[:2]) > 235 and color[2] < LIGHT_YELLOW_BLUE_LIMIT


class Area:
    """The box around some pixels."""

    def __init__(self, positions):
        columns, rows = zip(*positions)
        self.left, self.right, self.top, self.bottom = min(columns), max(columns), min(rows), max(rows)

    @property
    def center_x(self):
        return (self.left + self.right) / 2

    def contains(self, position, margin=0):
        x, y = position
        return self.left - margin <= x <= self.right + margin and self.top - margin <= y <= self.bottom + margin


def find_headdress(sprite, is_headdress):
    """The head of a level 1 soldier, whose headdress has a colour of its own. Weapons can share it."""
    matching = {position for position, color in sprite.pixels.items() if is_headdress(color)}
    return Area(max(find_connected_parts(matching), key=len))


def find_connected_parts(positions):
    remaining = set(positions)
    while remaining:
        part, border = set(), [remaining.pop()]
        while border:
            x, y = border.pop()
            part.add((x, y))
            neighbours = {(x + step_x, y + step_y) for step_x in (-1, 0, 1) for step_y in (-1, 0, 1)} & remaining
            remaining -= neighbours
            border.extend(neighbours)
        yield part


def recolor(sprite, choose_color):
    recolored = Sprite()
    recolored.pixels = {position: choose_color(position, color) for position, color in sprite.pixels.items()}
    return recolored


def split_sprite(sprite, is_in_front):
    front = Sprite()
    front.pixels = {position: color for position, color in sprite.pixels.items() if is_in_front(position, color)}
    return front


def scale_position(position, scale):
    return position[0] * scale, position[1] * scale


class Cape:
    def __init__(self, neck, direction, step, scale, cloth, hem):
        self.neck_x, self.neck_y = scale_position(neck, scale)
        self.scale = scale
        self.cloth = cloth
        self.hem = hem
        self.back = BACK_SIDES[direction]
        self.sway = math.sin(step * 2 * math.pi)
        self.phase = direction

    def draw(self, sprite):
        height = round(CAPE_LENGTH * self.scale)
        for row in range(height):
            share = row / height
            middle = self.neck_x + self.scale * (self.back * (1.5 + 6 * share ** 1.3) + 1.6 * self.sway * share ** 2)
            half_width = self.scale * (3.2 + 4.2 * share ** 0.7)
            for x in range(math.ceil(middle - half_width), math.floor(middle + half_width) + 1):
                side = (x - middle) / half_width
                if share <= 1 - 0.12 * side * side:
                    sprite.pixels[x, round(self.neck_y) + row] = self._get_color(side, share)

    def _get_color(self, side, share):
        fold = math.cos((side * CAPE_FOLD_COUNT + 0.5 * self.sway * share + 0.3 * self.phase) * math.pi)
        light = 0.56 + 0.22 * fold * (0.4 + 0.6 * share) - 0.16 * side - 0.2 * abs(side) ** 4
        return (self.hem if share > 1 - HEM_SHARE - 0.12 * side * side else self.cloth)(light)


def get_gold(light):
    return pick_from_ramp(GOLD, light)


def get_lapis(light):
    return pick_from_ramp(LAPIS, light)


def get_player_cloth(light):
    return PlayerShade(round(DARKEST_SHADE + (BRIGHTEST_SHADE - DARKEST_SHADE) * min(max(light, 0), 1)))


def add_cape(sprite, front, direction, cape, scale):
    """Puts the cape behind the soldier, or in front of his back when he walks away."""
    shadow = Sprite()
    shadow.pixels = {position: color for position, color in sprite.pixels.items() if color == SHADOW}
    body = Sprite()
    body.pixels = {position: color for position, color in sprite.pixels.items() if color != SHADOW}
    finished = scale_sprite(shadow, scale)
    layers = [scale_sprite(body, scale), cape, scale_sprite(front, scale)] if direction in AWAY_FROM_VIEWER else [
        cape, scale_sprite(body, scale)]
    for layer in layers:
        if layer is cape:
            layer.draw(finished)
        else:
            finished.draw(layer)
    return finished


def find_shield(sprite, head, is_rim):
    """The shield lies in front of a soldier who walks to the upper left; its rim shows where."""
    rim = [position for position, color in sprite.pixels.items()
           if is_rim(color) and position[1] > head.bottom - 2 and position[0] < head.right]
    return Area(rim) if len(rim) > 12 else None


class ElitePicture:
    """What the styles need to know about one picture."""

    def __init__(self, sprites, sequence, frame, scale):
        self.sprites = sprites
        self.frame = frame
        self.scale = scale
        self.sprite = sprites.read_sprite(sequence, frame)
        frames_per_direction = sprites.get_frame_count(sequence) // DIRECTION_COUNT
        self.direction, step = divmod(frame, frames_per_direction)
        self.step = step / frames_per_direction


def get_neck(head):
    return head.center_x, head.bottom - 3


def draw_golden_leader(picture, _):
    """A pharaoh as war leader: striped headdress, sword, shield and cape in gold and lapis blue."""
    head = find_headdress(picture.sprite, is_blue)
    shield = find_shield(picture.sprite, head, is_gray) if picture.direction == UPPER_LEFT else None

    def choose_color(position, color):
        brightness = get_brightness(color)
        if is_blue(color) and head.contains(position):
            return get_gold(brightness * 1.15) if brightness > 0.45 else get_lapis(0.15 + brightness)
        if is_gray(color):
            return get_gold(0.35 + brightness * 0.75)
        if is_orange(color) and is_collar(position, head):
            return get_lapis(0.6) if (position[0] + position[1]) % 3 == 0 else get_gold(0.45 + brightness * 0.6)
        return color

    golden = recolor(picture.sprite, choose_color)
    front = split_sprite(golden, lambda position, _: head.contains(position) or is_gray(
        picture.sprite.pixels[position]) or (shield is not None and shield.contains(position)))
    cape = Cape(get_neck(head), picture.direction, picture.step, picture.scale, get_gold, get_player_cloth)
    return add_cape(golden, front, picture.direction, cape, picture.scale)


def is_collar(position, head):
    return head.bottom - 1 <= position[1] <= head.bottom + 2 and abs(position[0] - head.center_x) <= 5


def draw_royal_guard(picture, head_sequence):
    """A level 3 swordsman: polished gold, bright steel and a cape in the player's colour."""
    head = find_headdress(picture.sprites.read_sprite(head_sequence, picture.frame), is_blue)
    shield = find_shield(picture.sprite, head, is_blue)

    def choose_color(position, color):
        brightness = get_brightness(color)
        if is_gray(color):
            return pick_from_ramp(STEEL, 0.25 + brightness)
        if is_blue(color):
            return get_lapis(0.3 + brightness * 1.4)
        is_armor = is_helmet(position, head) or (shield is not None and shield.contains(position))
        return get_gold(brightness * 1.5) if is_armor and is_orange(color) else color

    polished = recolor(picture.sprite, choose_color)
    front = split_sprite(polished, lambda position, _: head.contains(position) or is_gray(
        picture.sprite.pixels[position]) or (picture.direction == UPPER_LEFT and shield is not None
                                             and shield.contains(position)))
    cape = Cape(get_neck(head), picture.direction, picture.step, picture.scale, get_player_cloth, get_gold)
    return add_cape(polished, front, picture.direction, cape, picture.scale)


def is_helmet(position, head):
    return head.contains(position, 1) and position[1] < head.top + HEAD_HEIGHT * 0.55


def draw_golden_archer(picture, head_sequence):
    """A level 3 archer with golden helmet, armour and bow."""
    head = find_headdress(picture.sprites.read_sprite(head_sequence, picture.frame), is_gray)

    def choose_color(position, color):
        brightness = get_brightness(color)
        if is_blue(color):
            return get_lapis(0.3 + brightness * 1.4)
        if is_helmet(position, head) and is_orange(color):
            return get_gold(brightness * 1.5)
        if is_green(color):
            return get_gold(0.4 + brightness)
        if is_dark(color) and position[1] > head.bottom - 4:
            is_scale_edge = (position[0] + 2 * position[1]) % 4 == 0
            return get_gold(0.3 + brightness * 1.6 - (0.18 if is_scale_edge else 0))
        return color

    return scale_sprite(recolor(picture.sprite, choose_color), picture.scale)


class Sceptre:
    """A staff with a sun disc between two horns."""

    def __init__(self, hand, tilt, scale, metal, disc_radius):
        self.hand_x, self.hand_y = scale_position(hand, scale)
        self.way = math.sin(tilt), -math.cos(tilt)
        self.length = STAFF_LENGTH * scale
        self.metal = metal
        self.disc_radius = disc_radius

    def _get_point(self, share, side=0.0):
        """A point between the lower end and the disc, and to the side of the staff."""
        distance = (share - STAFF_HAND_SHARE) * self.length
        return (self.hand_x + self.way[0] * distance - self.way[1] * side,
                self.hand_y + self.way[1] * distance + self.way[0] * side)

    def draw(self, sprite, glow=0.0):
        step_count = round(self.length * 2)
        for step in range(step_count):
            share = step / step_count
            ring = 0.25 if step % 14 < 3 else 0
            for side, light in ((0, 0.75), (1, 0.4)):
                x, y = self._get_point(share, side)
                sprite.pixels[round(x), round(y)] = pick_from_ramp(self.metal, light + ring)
        self._draw_horns(sprite)
        self._draw_disc(sprite, glow)

    def _draw_horns(self, sprite):
        reach = self.disc_radius + 1.4
        for step in range(-14, 15):
            angle = step / 14 * 2.1
            x, y = self._get_point(1)
            horn_x = x - self.way[0] * reach * math.cos(angle) - self.way[1] * reach * math.sin(angle)
            horn_y = y - self.way[1] * reach * math.cos(angle) + self.way[0] * reach * math.sin(angle)
            sprite.pixels[round(horn_x), round(horn_y)] = pick_from_ramp(self.metal, 0.9)

    def _draw_disc(self, sprite, glow):
        center_x, center_y = self._get_point(1)
        reach = self.disc_radius + 2 * glow
        for y in range(math.floor(center_y - reach), math.ceil(center_y + reach) + 1):
            for x in range(math.floor(center_x - reach), math.ceil(center_x + reach) + 1):
                distance = math.hypot(x - center_x, y - center_y)
                if distance <= reach:
                    light = 1 - 0.55 * max(0, distance + 0.35 * (x - center_x) - 0.3) / reach
                    sprite.pixels[x, y] = (255, round(70 + 160 * light), round(20 + 200 * max(0, light - 0.6)))


SCEPTRE_KINDS = {1: (BRONZE, 2.4), 2: (STEEL, 2.9), 3: (GOLD, 3.4)}


def draw_sceptre_bearer(picture, options):
    """A medic with a sceptre that he raises for his spells; its size and metal show his level."""
    sprite = replace_missing_clothes(picture)
    is_healing = options.get("spell") == "heal"
    raised = math.sin(picture.step * math.pi) if "spell" in options else 0
    side = FACING_SIDES[picture.direction]
    if is_healing:
        sprite = recolor(sprite, lambda _, color: pick_from_ramp(HEALING_LIGHT, get_brightness(color) * 0.9)
                         if is_spark(color) else color)
    sway = 0 if "spell" in options else 0.06 * math.sin(picture.step * 2 * math.pi)
    hand = side * (7 + 5 * raised), -13 - 6 * raised
    metal, disc_radius = SCEPTRE_KINDS[options["level"]]
    sceptre = Sceptre(hand, side * (0.05 + 0.5 * raised) + sway, picture.scale, metal, disc_radius)
    finished = Sprite()
    if picture.direction in AWAY_FROM_VIEWER:
        sceptre.draw(finished, raised)
        body = scale_sprite(sprite, picture.scale)
        shadow = {position: color for position, color in body.pixels.items() if color == SHADOW}
        finished.pixels = {**shadow, **finished.pixels}
        finished.draw(body)
    else:
        finished.draw(scale_sprite(sprite, picture.scale))
        sceptre.draw(finished, raised)
    return finished


def replace_missing_clothes(picture):
    """Settlers III has no clothes for two directions of the spell, but the opposite ones look alike."""
    if any(isinstance(color, PlayerShade) for color in picture.sprite.pixels.values()):
        return picture.sprite
    mirrored = Sprite()
    mirrored.pixels = {position: color for position, color in picture.sprite.pixels.items() if color == SHADOW}
    opposite = picture.sprites.read_sprite(picture.mirrored_sequence, picture.frame)
    mirrored.pixels.update({(-x, y): color for (x, y), color in opposite.pixels.items() if color != SHADOW})
    return mirrored


def draw_with_style(style, sprites, sequence, frame, scale):
    """The finished picture for one Settlers III picture."""
    name = style["name"]
    picture = ElitePicture(sprites, sequence, frame, style.get("scale", scale))
    if name == "sceptre":
        first_sequence = style.get("firstSequence")
        if first_sequence is not None:
            picture.direction = sequence - first_sequence
            picture.step = frame / sprites.get_frame_count(sequence)
            picture.mirrored_sequence = first_sequence + DIRECTION_COUNT - 1 - picture.direction
        return draw_sceptre_bearer(picture, style)
    return {"goldenLeader": draw_golden_leader, "royalGuard": draw_royal_guard,
            "goldenArcher": draw_golden_archer}[name](picture, style.get("headSequence"))
