"""Reads job -> direction -> frame graphics from Settlers IV Gfx files."""
import os
import struct
from png_image import RgbaImage, rgb565_to_rgba

FILE_HEADER_SIZE = 0x14
SMALL_FRAME_HEADER_SIZE = 8
LARGE_FRAME_HEADER_SIZE = 12
# A first word above this cannot be a width, so it holds one-byte width and height instead.
LARGEST_WORD_WIDTH = 860
UNCOMPRESSED_IMAGE_TYPE = 32
TRANSPARENT_RUN = 0
SHADOW_RUN = 1
SHADOW_COLOR = (0, 0, 0, 110)
PALETTE_SIZE = 256


class Settlers4GraphicsFile:
    def __init__(self, directory, file_number):
        self._base_path = os.path.join(directory, str(file_number))
        self.frame_data = self._read_bytes("gfx")
        self.palette_data = self._read_bytes("p46")
        self.frame_offsets = self._read_offsets("gil")
        self.direction_offsets = self._read_offsets("dil")
        self.job_offsets = self._read_offsets("jil")
        self.palette_offsets = self._read_offsets("pi4")

    def _read_bytes(self, extension):
        with open(f"{self._base_path}.{extension}", "rb") as graphics_file:
            return graphics_file.read()

    def _read_offsets(self, extension):
        content = self._read_bytes(extension)[FILE_HEADER_SIZE:]
        return struct.unpack(f"<{len(content) // 4}I", content[:len(content) // 4 * 4])

    def get_direction_indexes(self, job_index):
        return _slice_indexes(self.job_offsets, job_index, len(self.direction_offsets))

    def get_frame_indexes(self, direction_index):
        return _slice_indexes(self.direction_offsets, direction_index, len(self.frame_offsets))

    def read_frame_header(self, frame_index):
        """Returns width, height, left, top, image type and offset of the pixel data."""
        offset = self.frame_offsets[frame_index]
        if struct.unpack_from("<H", self.frame_data, offset)[0] > LARGEST_WORD_WIDTH:
            width, height, left, top, image_type = struct.unpack_from("<BBbbB", self.frame_data, offset)
            return width, height, left, top, image_type, offset + SMALL_FRAME_HEADER_SIZE
        width, height, left, top, image_type = struct.unpack_from("<HHhhB", self.frame_data, offset)
        return width, height, left, top, image_type, offset + LARGE_FRAME_HEADER_SIZE

    def read_frame(self, frame_index, job_index):
        width, height, _, _, image_type, position = self.read_frame_header(frame_index)
        palette = struct.unpack_from(
            f"<{PALETTE_SIZE}H", self.palette_data, self.palette_offsets[job_index])
        image = RgbaImage(width, height)
        pixel_index = 0
        while pixel_index < width * height:
            value = self.frame_data[position]
            position += 1
            if image_type != UNCOMPRESSED_IMAGE_TYPE and value <= SHADOW_RUN:
                run_length = self.frame_data[position]
                position += 1
                if value == SHADOW_RUN:
                    _fill_run(image, pixel_index, run_length, SHADOW_COLOR)
                pixel_index += run_length
            else:
                image.set_pixel(pixel_index % width, pixel_index // width, rgb565_to_rgba(palette[value]))
                pixel_index += 1
        return image


class Settlers4InterfaceFile(Settlers4GraphicsFile):
    """Pictures of the menus, which are numbered directly and have a palette each."""

    def __init__(self, directory, file_number):
        self._base_path = os.path.join(directory, str(file_number))
        self.frame_data = self._read_bytes("gfx")
        self.palette_data = self._read_bytes("pa6")
        self.frame_offsets = self._read_offsets("gil")
        self.palette_offsets = self._read_offsets("pil")

    def read_picture(self, picture_index):
        return self.read_frame(picture_index, picture_index)


def _fill_run(image, pixel_index, run_length, color):
    for index in range(pixel_index, pixel_index + run_length):
        image.set_pixel(index % image.width, index // image.width, color)


def _slice_indexes(offsets, index, next_level_count):
    """Entries of one level run until the start of the next used entry; zero marks an unused entry."""
    if offsets[index] == 0:
        return range(0)
    first_index = (offsets[index] - FILE_HEADER_SIZE) // 4
    later_offsets = [offset for offset in offsets[index + 1:] if offset != 0]
    end_index = (later_offsets[0] - FILE_HEADER_SIZE) // 4 if later_offsets else next_level_count
    return range(first_index, end_index)
