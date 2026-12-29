"""Small pictures of the buildings for the menus, made from the pictures of the map."""
from placed_image import OPAQUE, PlacedImage, tint, turn_gray
from png_image import RgbaImage

# Space around the building inside the original pictures of both sizes.
PICTURE_MARGIN = 3
# The pictures of mines with their food have the food in the lower left corner.
FOOD_WIDTH = 15
FOOD_TOP = 36
# A selected building has a golden bracket in every corner.
BRACKET_LENGTH = 14
BRACKET_THICKNESS = 4
# The part of a round button inside its rim, and its gray, which gets darker downwards.
DISC_INNER_SHARE = 0.72
DISC_BRIGHTNESS = 165
DISC_SHADE = 25


def create_interface_pictures(building_pictures, finished_layer, construction_layer, interface, originals):
    """Pairs of (picture index, picture), each exactly as large as the original picture it replaces."""
    finished = crop_to_opaque(building_pictures[finished_layer].image)
    construction = crop_to_opaque(building_pictures[construction_layer].image)
    pictures = create_picture_set(finished, interface, originals)
    for index in interface.get("construction", []):
        pictures.append((index, draw_inside(construction, originals.read_picture(index))))
    for index in interface.get("withFood", []):
        pictures.append((index, draw_with_details(finished, originals.read_picture(index), is_in_food, FOOD_WIDTH)))
    for button in interface.get("buttons", []):
        pictures.append((button["picture"], draw_button(finished, originals.read_picture(button["picture"]), button)))
    for index in interface.get("discs", []):
        pictures.append((index, draw_on_disc(finished, originals.read_picture(index))))
    return pictures


def create_picture_set(source, interface, originals):
    pictures = [(index, draw_inside(source, originals.read_picture(index))) for index in interface.get("finished", [])]
    for index in interface.get("selected", []):
        pictures.append((index, draw_with_details(source, originals.read_picture(index), is_in_bracket)))
    return pictures


def draw_button(finished, original, button):
    """Menu buttons are silver or golden, and darker while they aren't pressed."""
    picture = PlacedImage(draw_inside(finished, original), 0, 0)
    return tint(turn_gray(picture) if button.get("isGray") else picture, button["tint"]).image


def draw_on_disc(finished, original):
    """Puts the building on a round silver button, in place of what is shown there."""
    disc = RgbaImage(original.width, original.height)
    disc.draw_image(original, 0, 0)
    # The shadow of the button lies to the right and below, so the disc is not in the middle of the picture.
    opaque = [(x, y) for y in range(original.height) for x in range(original.width)
              if original.get_pixel(x, y)[3] == OPAQUE]
    left, right = min(x for x, _ in opaque), max(x for x, _ in opaque)
    top, bottom = min(y for _, y in opaque), max(y for _, y in opaque)
    center_x, center_y = (left + right) // 2, (top + bottom) // 2
    radius = (right - left) * DISC_INNER_SHARE / 2
    for x, y in opaque:
        if (x - center_x) ** 2 + (y - center_y) ** 2 < radius ** 2:
            disc.set_pixel(x, y, (*[int(DISC_BRIGHTNESS - DISC_SHADE * (y - center_y) / radius)] * 3, OPAQUE))
    size = int(2 * radius)
    symbol = draw_inside(finished, RgbaImage(size, size))
    disc.draw_image(symbol, center_x - size // 2, center_y - size // 2)
    return disc


def crop_to_opaque(image):
    """Leaves out the shadow, which would make the building smaller."""
    opaque = [(x, y) for y in range(image.height) for x in range(image.width) if image.get_pixel(x, y)[3] == OPAQUE]
    left, top = min(x for x, _ in opaque), min(y for _, y in opaque)
    right, bottom = max(x for x, _ in opaque), max(y for _, y in opaque)
    cropped = RgbaImage(right - left + 1, bottom - top + 1)
    for x, y in opaque:
        cropped.set_pixel(x - left, y - top, image.get_pixel(x, y))
    return cropped


def draw_inside(source, original, reserved_left=0):
    """Centres the building in a picture of the original's size."""
    available_width = original.width - 2 * PICTURE_MARGIN - reserved_left
    available_height = original.height - 2 * PICTURE_MARGIN
    scale = min(available_width / source.width, available_height / source.height)
    width, height = int(source.width * scale), int(source.height * scale)
    left = reserved_left + (original.width - reserved_left - width) // 2
    top = (original.height - height) // 2
    picture = RgbaImage(original.width, original.height)
    for y in range(height):
        for x in range(width):
            picture.set_pixel(left + x, top + y, average_source_area(source, x, y, scale))
    return picture


def average_source_area(source, x, y, scale):
    """The average of the opaque pixels that one pixel of the smaller picture stands for."""
    columns = range(int(x / scale), max(int(x / scale) + 1, int((x + 1) / scale)))
    rows = range(int(y / scale), max(int(y / scale) + 1, int((y + 1) / scale)))
    pixels = [source.get_pixel(min(column, source.width - 1), min(row, source.height - 1))
              for row in rows for column in columns]
    opaque = [pixel for pixel in pixels if pixel[3] == OPAQUE]
    if 2 * len(opaque) < len(pixels):
        return 0, 0, 0, 0
    return tuple(sum(pixel[channel] for pixel in opaque) // len(opaque) for channel in range(3)) + (OPAQUE,)


def draw_with_details(source, original, is_detail, reserved_left=0):
    """Keeps a detail of the original picture, such as its frame."""
    picture = draw_inside(source, original, reserved_left)
    for y in range(original.height):
        for x in range(original.width):
            color = original.get_pixel(x, y)
            if color[3] == OPAQUE and is_detail(x, y, original):
                picture.set_pixel(x, y, color)
    return picture


def is_in_bracket(x, y, picture):
    horizontal_distance = min(x, picture.width - 1 - x)
    vertical_distance = min(y, picture.height - 1 - y)
    is_in_corner = horizontal_distance < BRACKET_LENGTH and vertical_distance < BRACKET_LENGTH
    return is_in_corner and min(horizontal_distance, vertical_distance) < BRACKET_THICKNESS


def is_in_food(x, y, _picture):
    return x < FOOD_WIDTH and y >= FOOD_TOP
