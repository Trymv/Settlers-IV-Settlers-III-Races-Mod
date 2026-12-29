"""Minimal RGBA image that can be composed and written as PNG without third-party packages."""
import struct
import zlib

BYTES_PER_PIXEL = 4


class RgbaImage:
    def __init__(self, width, height, fill_color=(0, 0, 0, 0)):
        self.width = width
        self.height = height
        self.pixels = bytearray(bytes(fill_color) * (width * height))

    def set_pixel(self, x, y, color):
        if 0 <= x < self.width and 0 <= y < self.height:
            offset = (y * self.width + x) * BYTES_PER_PIXEL
            self.pixels[offset:offset + BYTES_PER_PIXEL] = bytes(color)

    def get_pixel(self, x, y):
        offset = (y * self.width + x) * BYTES_PER_PIXEL
        return tuple(self.pixels[offset:offset + BYTES_PER_PIXEL])

    def draw_image(self, image, left, top):
        for y in range(image.height):
            for x in range(image.width):
                color = image.get_pixel(x, y)
                if color[3] > 0:
                    self.set_pixel(left + x, top + y, color)

    def save(self, path):
        row_size = self.width * BYTES_PER_PIXEL
        rows = b"".join(
            b"\0" + bytes(self.pixels[y * row_size:(y + 1) * row_size]) for y in range(self.height)
        )
        header = struct.pack(">IIBBBBB", self.width, self.height, 8, 6, 0, 0, 0)
        with open(path, "wb") as png_file:
            png_file.write(b"\x89PNG\r\n\x1a\n")
            png_file.write(_png_chunk(b"IHDR", header))
            png_file.write(_png_chunk(b"IDAT", zlib.compress(rows)))
            png_file.write(_png_chunk(b"IEND", b""))


def _png_chunk(chunk_type, content):
    checksum = zlib.crc32(chunk_type + content)
    return struct.pack(">I", len(content)) + chunk_type + content + struct.pack(">I", checksum)


def rgb565_to_rgba(value):
    red = (value >> 11) & 0x1F
    green = (value >> 5) & 0x3F
    blue = value & 0x1F
    return red * 255 // 31, green * 255 // 63, blue * 255 // 31, 255


def create_contact_sheet(images, column_count, cell_width, cell_height):
    row_count = (len(images) + column_count - 1) // column_count
    sheet = RgbaImage(column_count * cell_width, row_count * cell_height, (70, 110, 60, 255))
    for index, image in enumerate(images):
        if image is not None:
            left = (index % column_count) * cell_width + 2
            top = (index // column_count) * cell_height + 2
            sheet.draw_image(image, left, top)
    return sheet
