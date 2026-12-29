"""Pictures with a known map point, and the ways to combine and scale them."""
from collections import Counter
from png_image import RgbaImage

OPAQUE = 255
IMAGE_MARGIN = 2
# How far sharpened colours may go beyond the ones around them.
OVERSHOOT = 6
MIN_TOTAL_WEIGHT = 0.1


def get_cubic_weights(part):
    """Weights of four pixels in a row for a point between the middle two; these keep edges sharp."""
    return (((-part + 2) * part - 1) * part / 2, ((3 * part - 5) * part * part + 2) / 2,
            ((-3 * part + 4) * part + 1) * part / 2, (part - 1) * part * part / 2)


class PlacedImage:
    """An image together with the position of the building's map point inside it."""

    def __init__(self, image, left, top):
        self.image = image
        self.left = left
        self.top = top

    def get_pixel_at_offset(self, x, y):
        image_x, image_y = x + self.left, y + self.top
        if 0 <= image_x < self.image.width and 0 <= image_y < self.image.height:
            return self.image.get_pixel(image_x, image_y)
        return 0, 0, 0, 0


def read_placed_image(graphics, sequence_index, frame_index):
    frame_offset = graphics.read_frame_offsets(sequence_index)[frame_index]
    _, _, x_offset, y_offset = graphics.read_frame_header(frame_offset)
    return PlacedImage(graphics.read_frame(frame_offset), -x_offset, -y_offset)


def draw_above(upper, lower):
    left = max(upper.left, lower.left)
    top = max(upper.top, lower.top)
    width = left + max(upper.image.width - upper.left, lower.image.width - lower.left)
    height = top + max(upper.image.height - upper.top, lower.image.height - lower.top)
    merged = RgbaImage(width, height)
    merged.draw_image(lower.image, left - lower.left, top - lower.top)
    merged.draw_image(upper.image, left - upper.left, top - upper.top)
    return PlacedImage(merged, left, top)


def sample_scaled_pixel(placed, x, y):
    """Scales with sharp edges and uses the opaque neighbours only, so transparent edges never tint the sprite."""
    base_x, base_y = int(x // 1), int(y // 1)
    part_x, part_y = x - base_x, y - base_y
    weights = Counter()
    nearest = []
    for neighbour_x, weight_x in ((base_x, 1 - part_x), (base_x + 1, part_x)):
        for neighbour_y, weight_y in ((base_y, 1 - part_y), (base_y + 1, part_y)):
            color = placed.get_pixel_at_offset(neighbour_x, neighbour_y)
            weights[color[3]] += weight_x * weight_y
            if color[3] == OPAQUE:
                nearest.append(color)
    dominant_alpha = max(weights, key=weights.get)
    if dominant_alpha != OPAQUE:
        return 0, 0, 0, dominant_alpha
    channels = blend_opaque_pixels(placed, (base_x, base_y), (part_x, part_y))
    return tuple(limit_channel(value, near) for value, near in zip(channels, zip(*nearest))) + (OPAQUE,)


def blend_opaque_pixels(placed, base, parts):
    weights_x, weights_y = map(get_cubic_weights, parts)
    total, sums = 0, [0, 0, 0]
    for row, weight_y in enumerate(weights_y, base[1] - 1):
        for column, weight_x in enumerate(weights_x, base[0] - 1):
            color = placed.get_pixel_at_offset(column, row)
            if color[3] == OPAQUE:
                weight = weight_x * weight_y
                total += weight
                sums = [value + weight * channel for value, channel in zip(sums, color)]
    # Close to an edge the remaining weights can cancel each other out; the limits handle that.
    total = total if abs(total) > MIN_TOTAL_WEIGHT else 1
    return [value / total for value in sums]


def limit_channel(value, nearest):
    """Keeps sharpening from making bright or dark rings around details."""
    limited = min(max(value, min(nearest) - OVERSHOOT), max(nearest) + OVERSHOOT)
    return min(OPAQUE, max(0, int(limited + 0.5)))


def scale_onto_canvas(placed, scale, canvas_size, canvas_origin):
    canvas = RgbaImage(*canvas_size)
    for y in range(canvas.height):
        for x in range(canvas.width):
            source_x = (x - canvas_origin[0]) / scale
            source_y = (y - canvas_origin[1]) / scale
            canvas.set_pixel(x, y, sample_scaled_pixel(placed, source_x, source_y))
    return PlacedImage(canvas, *canvas_origin)


def scale_to_common_canvas(placed_images, scale):
    """The renderer blends construction and finished images, which therefore need equal sizes."""
    left = int(max(p.left for p in placed_images) * scale) + IMAGE_MARGIN
    top = int(max(p.top for p in placed_images) * scale) + IMAGE_MARGIN
    right = int(max(p.image.width - p.left for p in placed_images) * scale) + IMAGE_MARGIN
    bottom = int(max(p.image.height - p.top for p in placed_images) * scale) + IMAGE_MARGIN
    canvas_size = (left + right, top + bottom)
    return [scale_onto_canvas(placed, scale, canvas_size, (left, top)) for placed in placed_images]


def is_inside_polygon(x, y, polygon):
    is_inside = False
    for (x1, y1), (x2, y2) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            is_inside = not is_inside
    return is_inside


def tint(placed, factors):
    """Multiplies the red, green and blue of a picture, for example to give stones another colour."""
    image = RgbaImage(placed.image.width, placed.image.height)
    for y in range(image.height):
        for x in range(image.width):
            *color, alpha = placed.image.get_pixel(x, y)
            tinted = [min(OPAQUE, int(channel * factor)) for channel, factor in zip(color, factors)]
            image.set_pixel(x, y, (*tinted, alpha))
    return PlacedImage(image, placed.left, placed.top)


def keep_pixels(placed, is_kept):
    """Clears every pixel for which is_kept(x, y, color), relative to the map point, is false."""
    image = RgbaImage(placed.image.width, placed.image.height)
    for y in range(image.height):
        for x in range(image.width):
            color = placed.image.get_pixel(x, y)
            if color[3] > 0 and is_kept(x - placed.left, y - placed.top, color):
                image.set_pixel(x, y, color)
    return PlacedImage(image, placed.left, placed.top)


def turn_gray(placed):
    image = RgbaImage(placed.image.width, placed.image.height)
    for y in range(image.height):
        for x in range(image.width):
            *color, alpha = placed.image.get_pixel(x, y)
            image.set_pixel(x, y, (*[sum(color) // 3] * 3, alpha))
    return PlacedImage(image, placed.left, placed.top)
