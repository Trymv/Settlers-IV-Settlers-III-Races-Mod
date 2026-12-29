"""Pictures of settlers, soldiers, ships and siege engines for the menus."""
from interface_pictures import create_picture_set
from png_image import RgbaImage
from unit_pack import create_vehicle_sprite, open_sprite_file
from unit_pictures import OPAQUE, SHADOW, PlayerShade, Sprite, choose_frame, get_options
from unit_styles import draw_with_style

# People in the original pictures look to the lower left, ships and siege engines to the lower right.
PORTRAIT_DIRECTION = 2
VEHICLE_DIRECTION = 1
BRIGHTEST_SHADE = 31
# The clothes have the colour of the first player, because menu pictures can't follow the player's colour.
CLOTHES_COLOR = (225, 40, 30)


def create_portraits(units, settlers3_directory, originals):
    """Pairs of (picture index, picture)."""
    portraits = []
    for portrait in units["portraits"]:
        portraits += create_picture_set(render_unit(units, settlers3_directory, portrait), portrait, originals)
    return portraits


def render_unit(units, directory, portrait):
    if "vehicle" in portrait:
        return render_sprite(create_vehicle_sprite(directory, units["vehicles"][portrait["vehicle"]],
                                                   (VEHICLE_DIRECTION, 0, 0)))
    animation = units["animations"][str(portrait["animation"])]
    sprites = open_sprite_file(directory, animation[1])
    sequence, frame = choose_frame(animation, sprites, PORTRAIT_DIRECTION, 0, 1)
    style = get_options(animation).get("style")
    if style is None:
        return render_sprite(sprites.read_sprite(sequence, frame))
    return render_sprite(draw_with_style({**style, "scale": 1}, sprites, sequence, frame, 1))


def render_sprite(sprite):
    visible = Sprite()
    visible.pixels = {place: color for place, color in sprite.pixels.items() if color != SHADOW}
    left, top, right, bottom = visible.get_bounds()
    image = RgbaImage(right - left, bottom - top)
    for (x, y), color in visible.pixels.items():
        image.set_pixel(x - left, y - top, (*get_portrait_color(color), OPAQUE))
    return image


def get_portrait_color(color):
    if isinstance(color, PlayerShade):
        return tuple(channel * color.brightness // BRIGHTEST_SHADE for channel in CLOTHES_COLOR)
    return color
