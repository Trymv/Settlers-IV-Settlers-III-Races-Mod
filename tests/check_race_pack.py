"""Usage: check_race_pack.py <pack> <output png> ; decodes a pack strictly row by row, as the game does."""
import io
import os
import struct
import sys
import wave
import xml.etree.ElementTree as ElementTree
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
from png_image import RgbaImage, create_contact_sheet, rgb565_to_rgba

SHADOW = (0, 0, 0, 110)


def decode(data, palette, is_interface_picture=False):
    width, height = struct.unpack_from("<HH", data)
    image = RgbaImage(width, height)
    position = 12
    row_count = height if is_interface_picture else height - 1
    for y in range(row_count):
        x = 0
        while x < width:
            index = data[position]
            position += 1
            if index <= 1:
                for run_x in range(x, x + data[position]):
                    image.set_pixel(run_x, y, SHADOW if index else (0, 0, 0, 0))
                x += data[position]
                position += 1
            else:
                image.set_pixel(x, y, rgb565_to_rgba(palette[index]))
                x += 1
        assert x == width, "a run crosses the end of a row"
    assert data[position:] == b"\x01\x00", "the end marker must follow the last drawn row"
    return image


with open(sys.argv[1], "rb") as pack_file:
    pack = pack_file.read()
assert pack[:8] == b"S4RACE11"
palette_count = struct.unpack_from("<I", pack, 8)[0]
palettes = [struct.unpack_from("<1024H", pack, 12 + 2048 * i) for i in range(palette_count)]
offset = 12 + 2048 * palette_count
image_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
images = []
for _ in range(image_count):
    number, palette_index, size = struct.unpack_from("<IiI", pack, offset)
    record = pack[offset + 12:offset + 12 + size]
    offset += 12 + size
    print("replaces image", number, "hidden" if palette_index < 0 else struct.unpack_from("<HHhhHH", record))
    if palette_index >= 0:
        images.append(decode(record, palettes[palette_index]))
placement_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
for _ in range(placement_count):
    number, *flag_move, soldier_count = struct.unpack_from("<I4iI", pack, offset)
    offset += 24
    moves = [struct.unpack_from("<4i", pack, offset + 16 * i) for i in range(soldier_count)]
    offset += 16 * soldier_count
    print("placement for", number, "flag", flag_move, "soldiers", moves)
door_count = struct.unpack_from("<I", pack, offset)[0]
doors = [struct.unpack_from("<4i", pack, offset + 4 + 16 * i) for i in range(door_count)]
offset += 4 + 16 * door_count
print("doors (race, building, x, y):", doors)


def read_entries(entry_format):
    """Reads a count and that many entries of a fixed size."""
    global offset
    count = struct.unpack_from("<I", pack, offset)[0]
    size = struct.calcsize(entry_format)
    entries = [struct.unpack_from(entry_format, pack, offset + 4 + size * i) for i in range(count)]
    offset += 4 + size * count
    return entries


print("smoke (race, building, old and new place):", read_entries("<6i"))
route_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
for _ in range(route_count):
    route_building = struct.unpack_from("<2i", pack, offset)
    offset += 8
    print("route for", route_building, read_entries("<4i"))
interface_file, picture_count = struct.unpack_from("<2I", pack, offset)
offset += 8
interface_images = []
for _ in range(picture_count):
    number, palette_index, size = struct.unpack_from("<IiI", pack, offset)
    record = pack[offset + 12:offset + 12 + size]
    offset += 12 + size
    assert struct.unpack_from("<HHhhI", record)[2:] == (0, 0, 1), "unexpected interface picture header"
    interface_images.append(decode(record, palettes[palette_index], True))
print("interface file", interface_file, "with", picture_count, "pictures")


def check_unit_picture(record):
    """Decodes only the run structure, because there are thousands of these pictures."""
    is_small = struct.unpack_from("<H", record)[0] > 860
    width, height, left, top = struct.unpack_from("<4B" if is_small else "<4H", record)
    assert left < width and top < height, "the map point must lie inside the picture"
    position, pixel_count = 8 if is_small else 12, 0
    drawn_rows = height if is_small else height - 1
    while pixel_count < width * drawn_rows:
        is_run = record[position] <= 1
        pixel_count += record[position + 1] if is_run else 1
        position += 2 if is_run else 1
    assert pixel_count == width * drawn_rows and record[position:] == b"\x01\x00", "damaged unit picture"
    return struct.unpack_from("<I", record, 4)[0] if is_small else struct.unpack_from("<H", record, 10)[0]


unit_palette_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4 + 4096 * unit_palette_count
unit_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
unit_numbers = set()
for _ in range(unit_count):
    palette_index, size = struct.unpack_from("<2I", pack, offset)
    assert palette_index < unit_palette_count
    unit_numbers.add(check_unit_picture(pack[offset + 8:offset + 8 + size]))
    offset += 8 + size
assert len(unit_numbers) == unit_count, "unit pictures need numbers of their own"
replaced_units = read_entries("<2I")
assert all(index < unit_count for _, index in replaced_units)
print("units:", unit_palette_count, "palettes,", unit_count, "pictures,", len(replaced_units), "originals")


def read_sized():
    global offset
    size = struct.unpack_from("<I", pack, offset)[0]
    offset += 4 + size
    return pack[offset - size:offset]


sound_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
for _ in range(sound_count):
    sound_number, alternative_count = struct.unpack_from("<2I", pack, offset)
    offset += 8
    for _ in range(alternative_count):
        with wave.open(io.BytesIO(read_sized())) as sound:
            assert sound.getframerate() == 22050 and sound.getnframes() > 0, f"damaged sound {sound_number}"
track_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
print("sounds:", sound_count, "music:", [(read_sized().decode(), read_sized().decode()) for _ in range(track_count)])
base_race, symbol_count = struct.unpack_from("<2I", pack, offset)
_, palette_index, size = struct.unpack_from("<IiI", pack, offset + 8)
symbol = decode(pack[offset + 20:offset + 20 + size], palettes[palette_index], True)
offset += 20 + size
assert symbol_count == 1 and (symbol.width, symbol.height) == (30, 24), "the menu symbol has the wrong size"
print("based on race", base_race)



def read_images():
    global offset
    count = struct.unpack_from("<I", pack, offset)[0]
    offset += 4
    read = {}
    for _ in range(count):
        number, palette_index, size = struct.unpack_from("<IiI", pack, offset)
        read[number] = (pack[offset + 12:offset + 12 + size], palettes[palette_index])
        offset += 12 + size
    return read


goods_images = read_images()
assert all(struct.unpack_from("<H", data, 8)[0] == 0x0601 for data, _ in goods_images.values())
print("goods pictures:", sorted(goods_images))
print("piles (race, building, good, tile, picture):", read_entries("<7i"))
print("additional buildings (number, replaced, picture):", read_entries("<3i"), "shares:", read_entries("<3i"))
text_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
for _ in range(text_count):
    offset += 4
    assert read_sized(), "empty text"
file_count = struct.unpack_from("<I", pack, offset)[0]
offset += 4
for _ in range(file_count):
    file_name, race_id, entries = read_sized(), read_sized(), read_sized()
    ElementTree.fromstring(b"<race>" + entries + b"</race>")
    print("game data:", file_name.decode(), race_id.decode(), len(entries), "characters")
spells = read_entries("<5i")
assert all(0 < maximum_range <= 13 for _, maximum_range, *_ in spells)
print("soldier spells (settler, range, pictures of flight, hit and healing):", spells)
priest_spells = read_entries("<10i")
assert all(0 <= slot < 8 and 0 <= race < 5 and 0 <= source < 8 for slot, race, source, *_ in priest_spells)
print("priest spells (slot, source, radius, limit, seconds, picture, sound, picture on soldiers, fields of grain):", priest_spells)
costs = read_entries("<5i")
assert len(costs) == len({cost[:2] for cost in costs}) and all(min(cost) >= 0 for cost in costs)
print("building costs (race, building, stone, boards, gold):", costs)
print("desert race, direction of guards:", struct.unpack_from("<2i", pack, offset))
offset += 8
assert offset == len(pack)
create_contact_sheet([decode(*image) for image in goods_images.values()], 8, 120, 90).save(
    sys.argv[2].replace(".png", "_goods.png"))
create_contact_sheet(images, 10, 330, 300).save(sys.argv[2])
create_contact_sheet(interface_images, 15, 88, 80).save(sys.argv[2].replace(".png", "_interface.png"))
print("pack OK")
