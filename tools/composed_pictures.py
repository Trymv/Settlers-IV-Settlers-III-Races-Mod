"""Builds pictures that neither game has, by putting parts of several pictures together.

A part is {"file", "sequence", "frame"} of Settlers III or {"job", "layer"} of a Settlers IV building.
Parts of Settlers III stand with the middle of their lower edge at "position"; those of Settlers IV keep their place.
Optional: "scale", "tint", "keptArea" and "erasedArea" (polygons; for Settlers III in pixels of the source picture),
"isMirrored" and "hasShadow" for Settlers III, and "keepsShadow" for Settlers IV.
"""
import glob
import os
from functools import lru_cache
from placed_image import (OPAQUE, PlacedImage, draw_above, is_inside_polygon, keep_pixels, read_placed_image,
                          scale_to_common_canvas, tint)
from png_image import RgbaImage
from settlers3_graphics import SHADOW_COLOR, Settlers3GraphicsFile
from settlers4_graphics import Settlers4GraphicsFile

SETTLERS4_BUILDING_FILE = 10
# How far the shadow of a point falls to the right and upwards, for every pixel of its height.
SHADOW_STEP_RIGHT = 0.75
SHADOW_STEP_UP = 0.35
SHADED_BRIGHTNESS = 0.55


class ComposedPictures:
    def __init__(self, settlers3_directory, settlers4_directory):
        self.settlers3_directory = settlers3_directory
        self.settlers4_directory = settlers4_directory

    def compose(self, parts):
        composed = self._read_part(parts[0])
        for part in parts[1:]:
            composed = lay_over(self._read_part(part), composed)
        return composed

    def _read_part(self, part):
        placed = self._read_settlers4_part(part) if "job" in part else self._read_settlers3_part(part)
        return tint(placed, part["tint"]) if "tint" in part else placed

    def _read_settlers4_part(self, part):
        """A house that is erased has to take its shadow with it, so shadows only stay on request."""
        graphics = open_settlers4_file(self.settlers4_directory)
        direction = graphics.get_direction_indexes(part["job"])[part["layer"]]
        frame = graphics.get_frame_indexes(direction)[0]
        _, _, left, top, *_ = graphics.read_frame_header(frame)
        placed = PlacedImage(graphics.read_frame(frame, part["job"]), left, top)
        erased_area = part.get("erasedArea", [])
        # The last two rows of the original hold remains of its end marker.
        lowest_row = placed.image.height - placed.top - 2
        return keep_pixels(placed, lambda x, y, color: (color[3] == OPAQUE or "keepsShadow" in part)
                           and y < lowest_row
                           and not (erased_area and is_inside_polygon(x, y, erased_area)))

    def _read_settlers3_part(self, part):
        sprites = open_settlers3_file(self.settlers3_directory, part["file"])
        sprite = read_placed_image(sprites, part["sequence"], part["frame"])
        if "keptArea" in part:
            sprite = keep_pixels(sprite, lambda x, y, _: is_inside_polygon(x + sprite.left, y + sprite.top,
                                                                          part["keptArea"]))
        base_x, base_y = find_base(sprite.image)
        base_x, base_y = base_x - sprite.left, base_y - sprite.top
        based = PlacedImage(sprite.image, sprite.left + base_x, sprite.top + base_y)
        if part.get("isMirrored"):
            based = mirror(based)
        scaled = scale_to_common_canvas([based], part.get("scale", 1))[0]
        if part.get("hasShadow"):
            scaled = draw_above(scaled, cast_shadow(scaled))
        x, y = part["position"]
        return PlacedImage(scaled.image, scaled.left - x, scaled.top - y)


@lru_cache
def open_settlers3_file(directory, file_number):
    path = glob.glob(os.path.join(directory, f"?iedler3_{file_number:02}.f8007e01f.dat"))[0]
    return Settlers3GraphicsFile(path)


@lru_cache
def open_settlers4_file(directory):
    return Settlers4GraphicsFile(directory, SETTLERS4_BUILDING_FILE)


def find_base(image):
    """The middle of the lower edge of what the picture shows."""
    opaque = [(x, y) for y in range(image.height) for x in range(image.width) if image.get_pixel(x, y)[3] == OPAQUE]
    columns = [x for x, _ in opaque]
    return (min(columns) + max(columns)) // 2, max(y for _, y in opaque)


def lay_over(upper, lower):
    """Shadows darken the parts below them, because a shadow of the game only darkens the bare ground."""
    merged = draw_above(upper, lower)
    for y in range(upper.image.height):
        for x in range(upper.image.width):
            offset = x - upper.left, y - upper.top
            below = lower.get_pixel_at_offset(*offset)
            if upper.image.get_pixel(x, y) == SHADOW_COLOR and below[3] == OPAQUE:
                darkened = [int(channel * SHADED_BRIGHTNESS) for channel in below[:3]]
                merged.image.set_pixel(offset[0] + merged.left, offset[1] + merged.top, (*darkened, OPAQUE))
    return merged


def cast_shadow(placed):
    """Lays the outline of a picture on the ground, in the direction of the shadows of Settlers IV."""
    extra_width = int(placed.top * SHADOW_STEP_RIGHT) + 1
    image = RgbaImage(placed.image.width + extra_width, placed.image.height)
    for ground_y in range(placed.top + 1):
        height = int((placed.top - ground_y) / SHADOW_STEP_UP)
        source_y = placed.top - height
        for x in range(placed.image.width if source_y >= 0 else 0):
            if placed.image.get_pixel(x, source_y)[3] == OPAQUE:
                image.set_pixel(x + int(height * SHADOW_STEP_RIGHT), ground_y, SHADOW_COLOR)
    return PlacedImage(image, placed.left, placed.top)


def mirror(placed):
    image = RgbaImage(placed.image.width, placed.image.height)
    for y in range(image.height):
        for x in range(image.width):
            image.set_pixel(image.width - 1 - x, y, placed.image.get_pixel(x, y))
    return PlacedImage(image, image.width - 1 - placed.left, placed.top)
