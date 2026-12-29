"""Usage: preview_guards.py <race json> <Settlers III GFX dir> <Settlers IV Gfx dir> <output png>

Draws towers and castle with all their guards, the way the game does: building, guards, front walls.
"""
import json
import os
import sys
from build_race_pack import RacePackBuilder, read_building_info
from png_image import RgbaImage, create_contact_sheet
from unit_pictures import OPAQUE, PlayerShade, SHADOW, SpriteFile, choose_frame, scale_sprite

SWORDSMAN_ANIMATION = 227
ARCHER_ANIMATION = 236
BRIGHTEST_SHADE = 31
PLAYER_COLOR = (60, 90, 255)
WALL_LAYER = "2"
MARGIN = 40
ZOOM = 2


def draw_guard(picture, sprite, left, top):
    for (x, y), color in sprite.pixels.items():
        if isinstance(color, PlayerShade):
            color = tuple(channel * color.brightness // BRIGHTEST_SHADE for channel in PLAYER_COLOR)
        if color != SHADOW:
            picture.set_pixel(left + x, top + y, (*color, OPAQUE))


def draw_building(race, units, building, directories):
    builder = RacePackBuilder(race, *directories)
    layers = {key: layer for key, layer in building["layers"].items() if key in ("1", WALL_LAYER)}
    finished, wall = builder.create_layer_images({**building, "layers": layers})
    picture = RgbaImage(finished.image.width + 2 * MARGIN, finished.image.height + 2 * MARGIN, (70, 110, 60, OPAQUE))
    picture.draw_image(finished.image, MARGIN, MARGIN)
    for settler, position in zip(read_building_info(directories[1], building).iter("settler"), building["soldiers"]):
        job = ARCHER_ANIMATION if settler.findtext("top") == "true" else SWORDSMAN_ANIMATION
        animation = units["animations"][str(job)]
        sprites = SpriteFile(directories[0], animation[1])
        frame = choose_frame(animation, sprites, int(settler.findtext("direction")), 0, 1)
        sprite = scale_sprite(sprites.read_sprite(*frame), units["scale"])
        draw_guard(picture, sprite, MARGIN + finished.left + position[0], MARGIN + finished.top + position[1])
    picture.draw_image(wall.image, MARGIN + finished.left - wall.left, MARGIN + finished.top - wall.top)
    return enlarge(picture)


def enlarge(picture):
    enlarged = RgbaImage(picture.width * ZOOM, picture.height * ZOOM)
    for y in range(enlarged.height):
        for x in range(enlarged.width):
            enlarged.set_pixel(x, y, picture.get_pixel(x // ZOOM, y // ZOOM))
    return enlarged


def main():
    race_path, settlers3_directory, settlers4_directory, output_path = sys.argv[1:]
    with open(race_path, encoding="utf-8") as race_file:
        race = json.load(race_file)
    with open(os.path.join(os.path.dirname(race_path), race["unitsFile"]), encoding="utf-8") as units_file:
        units = json.load(units_file)
    pictures = [draw_building(race, units, building, (settlers3_directory, settlers4_directory))
                for building in race["buildings"] if building.get("soldiers")]
    create_contact_sheet(pictures, len(pictures), max(p.width for p in pictures) + ZOOM,
                         max(p.height for p in pictures) + ZOOM).save(output_path)


if __name__ == "__main__":
    main()
