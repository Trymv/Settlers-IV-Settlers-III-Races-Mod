"""Usage: fit_buildings.py <race json> <Settlers III GFX dir> <Settlers IV Gfx dir> <Settlers III doors json>
                         [building name...]

Suggests a scale and offset for each building of a race. The lower edge of the picture should follow
the lower edge of the blocked ground, and its door should be near the tile where settlers enter.
"unmodified" shows how well the original building fits its own ground, as a yardstick.
"""
import json
import os
import sys
from concurrent.futures import ProcessPoolExecutor
from build_race_pack import (FINISHED_LAYER, MAX_WORKER_COUNT, OPAQUE, PlacedImage,
                             read_building_info, read_ground_tiles, read_offset, read_placed_image)
from settlers3_graphics import Settlers3GraphicsFile
from settlers4_graphics import Settlers4GraphicsFile

SETTLERS3_TILE_SIZE = (16, 9)
# Measured from the blocked tiles and image outlines of the Roman buildings.
SETTLERS4_TILE_SIZE = (22, 12.2)
COLUMN_WIDTH = 4
SCALES = [scale / 100 for scale in range(115, 191, 5)]
NATURAL_SCALE = 1.4
# Settlers standing on a wall look worse than ground that is blocked without a reason.
OVERLAP_WEIGHT = 1.5
DOOR_WEIGHT = 0.12
SCALE_WEIGHT = 12
MISSING_COLUMN_COST = 25


def get_tile_position(tile, tile_size):
    x, y = tile
    return (x - y / 2) * tile_size[0], y * tile_size[1]


def read_blocked_tiles(building_info):
    return read_ground_tiles(building_info, "blockPosLines")


def get_ground_edge(tiles):
    """Lowest blocked position for every column."""
    edge = {}
    for tile in tiles:
        center_x, center_y = get_tile_position(tile, SETTLERS4_TILE_SIZE)
        half_width, half_height = SETTLERS4_TILE_SIZE[0] / 2, SETTLERS4_TILE_SIZE[1] / 2
        for column in range(round((center_x - half_width) / COLUMN_WIDTH),
                            round((center_x + half_width) / COLUMN_WIDTH)):
            edge[column] = max(edge.get(column, center_y), center_y + half_height)
    return edge


def get_picture_edge(placed):
    """Lowest opaque pixel of every image column, relative to the map point."""
    points = []
    for x in range(placed.image.width):
        opaque_rows = [y for y in range(placed.image.height) if placed.image.get_pixel(x, y)[3] == OPAQUE]
        if opaque_rows:
            points.append((x - placed.left, max(opaque_rows) - placed.top))
    return points


def scale_edge(points, scale, offset):
    edge = {}
    for x, y in points:
        column = round((x * scale + offset[0]) / COLUMN_WIDTH)
        edge[column] = max(edge.get(column, -1000), y * scale + offset[1])
    return edge


def get_edge_cost(ground_edge, picture_edge):
    first, last = min(ground_edge), max(ground_edge)
    cost = 0
    for column, picture_y in picture_edge.items():
        nearest = min(max(column, first), last)
        columns_outside = abs(column - nearest)
        overlap = picture_y - ground_edge[nearest] + columns_outside * COLUMN_WIDTH
        cost += OVERLAP_WEIGHT * overlap if overlap > 0 else -overlap * (columns_outside == 0)
    cost += MISSING_COLUMN_COST * len(ground_edge.keys() - picture_edge.keys())
    return cost / len(ground_edge)


def find_best_fit(ground_edge, target_door, picture_points, source_door):
    door_x, door_y = get_tile_position(source_door, SETTLERS3_TILE_SIZE)

    def get_cost(scale, x, y):
        door_distance = (abs(door_x * scale + x - target_door[0]) + abs(door_y * scale + y - target_door[1]))
        return (get_edge_cost(ground_edge, scale_edge(picture_points, scale, (x, y)))
                + DOOR_WEIGHT * door_distance + SCALE_WEIGHT * abs(scale - NATURAL_SCALE))

    def find_best(scales, x_values, y_values):
        return min((get_cost(scale, x, y), scale, x, y) for scale in scales for x in x_values for y in y_values)

    _, scale, x, y = find_best(SCALES[::3], range(-60, 61, 12), range(-60, 61, 12))
    near_scales = [near for near in SCALES if abs(near - scale) < 0.13]
    return find_best(near_scales, range(x - 9, x + 10, 3), range(y - 9, y + 10, 3))


def read_original_picture(settlers4_directory, building):
    graphics = Settlers4GraphicsFile(settlers4_directory, building["baseGraphicsFile"])
    direction = graphics.get_direction_indexes(building["baseJob"])[FINISHED_LAYER]
    frame = graphics.get_frame_indexes(direction)[0]
    _, _, left, top = graphics.read_frame_header(frame)[:4]
    image = graphics.read_frame(frame, building["baseJob"])
    # The end marker of original images is not a visible row.
    image.height -= 1
    return PlacedImage(image, left, top)


def describe_fit(arguments):
    race, building, settlers3_directory, settlers4_directory, doors = arguments
    info = read_building_info(settlers4_directory, building)
    ground_edge = get_ground_edge(read_blocked_tiles(info))
    door = get_tile_position(read_offset(info.find("door")), SETTLERS4_TILE_SIZE)
    sprites = Settlers3GraphicsFile(os.path.join(settlers3_directory, race["sourceGraphics"]))
    finished = building["layers"][str(FINISHED_LAYER)]
    points = get_picture_edge(read_placed_image(sprites, building["sourceSequence"], finished["spriteFrame"]))
    original_points = get_picture_edge(read_original_picture(settlers4_directory, building))
    original_cost = get_edge_cost(ground_edge, scale_edge(original_points, 1, (0, 0)))
    scale, offset = building.get("scale", race["scale"]), building.get("offset", (0, 0))
    current_cost = get_edge_cost(ground_edge, scale_edge(points, scale, offset))
    source_door = doors.get(str(building["sourceSequence"]), (0, 0))
    _, best_scale, x, y = find_best_fit(ground_edge, door, points, source_door)
    best_cost = get_edge_cost(ground_edge, scale_edge(points, best_scale, (x, y)))
    return (f"{building['name']:18} unmodified {original_cost:5.1f}  now {scale} {list(offset)} {current_cost:5.1f}"
            f"  best {best_scale} [{x}, {y}] {best_cost:5.1f}")


def main():
    race_path, settlers3_directory, settlers4_directory, doors_path, *names = sys.argv[1:]
    with open(race_path, encoding="utf-8") as race_file:
        race = json.load(race_file)
    with open(doors_path, encoding="utf-8") as doors_file:
        doors = json.load(doors_file)
    tasks = [(race, building, settlers3_directory, settlers4_directory, doors) for building in race["buildings"]
             if not names or building["name"] in names]
    with ProcessPoolExecutor(MAX_WORKER_COUNT) as executor:
        for description in executor.map(describe_fit, tasks):
            print(description)


if __name__ == "__main__":
    main()
