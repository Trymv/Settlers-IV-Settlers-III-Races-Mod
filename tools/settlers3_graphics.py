"""Reads sprite sequences from Settlers III GFX .dat files (565 colour variant)."""
import struct
from png_image import RgbaImage, rgb565_to_rgba

SECTION_TABLE_OFFSET = 0x34
SECTION_COUNT = 8
SPRITE_SECTION_ID = 0x106
SHADOW_SECTION_ID = 0x5982
TORSO_SECTION_ID = 0x3112
TORSO_BRIGHTNESS_MAX = 31
SHADOW_COLOR = (0, 0, 0, 110)
SPRITE_HEADER_SIZE = 12
RUN_LENGTH_MASK = 0xFF
RUN_SKIP_MASK = 0x7F
END_OF_LINE_FLAG = 0x8000


class Settlers3GraphicsFile:
    section_id = SPRITE_SECTION_ID

    def __init__(self, path):
        with open(path, "rb") as graphics_file:
            self.data = graphics_file.read()
        self.sequence_offsets = self._read_sequence_offsets()

    def _read_sequence_offsets(self):
        section_offsets = struct.unpack_from(f"<{SECTION_COUNT}I", self.data, SECTION_TABLE_OFFSET)
        for section_offset in section_offsets:
            section_id, _, entry_count = struct.unpack_from("<IHH", self.data, section_offset)
            if section_id == self.section_id:
                return struct.unpack_from(f"<{entry_count}I", self.data, section_offset + 8)
        raise ValueError(f"Section {self.section_id:#x} not found")

    def read_frame_offsets(self, sequence_index):
        sequence_offset = self.sequence_offsets[sequence_index]
        if sequence_offset == 0:
            return []
        frame_count = self.data[sequence_offset + 7]
        relative_offsets = struct.unpack_from(f"<{frame_count}I", self.data, sequence_offset + 8)
        return [sequence_offset + relative_offset for relative_offset in relative_offsets]

    def read_frame_header(self, frame_offset):
        """Returns width, height, x offset and y offset."""
        return struct.unpack_from("<HHhh", self.data, frame_offset + 4)

    def read_frame(self, frame_offset):
        width, height, _, _ = self.read_frame_header(frame_offset)
        image = RgbaImage(width, height)
        # Runs start on an even address, so frames at an odd offset have one padding byte.
        position = frame_offset + SPRITE_HEADER_SIZE + frame_offset % 2
        x = y = 0
        while y < height:
            run_info = struct.unpack_from("<H", self.data, position)[0]
            position += 2
            run_length = run_info & RUN_LENGTH_MASK
            x += (run_info >> 8) & RUN_SKIP_MASK
            colors, position = self._read_run_colors(position, run_length)
            for color in colors:
                image.set_pixel(x, y, color)
                x += 1
            if run_info & END_OF_LINE_FLAG:
                x = 0
                y += 1
        return image

    def _read_run_colors(self, position, run_length):
        values = struct.unpack_from(f"<{run_length}H", self.data, position)
        return [rgb565_to_rgba(value) for value in values], position + run_length * 2


class Settlers3ShadowFile(Settlers3GraphicsFile):
    """Shadows use the same run layout as sprites, but the runs carry no colours."""

    section_id = SHADOW_SECTION_ID

    def _read_run_colors(self, position, run_length):
        return [SHADOW_COLOR] * run_length, position


class Settlers3TorsoFile(Settlers3GraphicsFile):
    """The clothes in the player's colour, stored as one brightness byte for each pixel."""

    section_id = TORSO_SECTION_ID

    def _read_run_colors(self, position, run_length):
        values = [min(value, TORSO_BRIGHTNESS_MAX) for value in self.data[position:position + run_length]]
        next_position = position + run_length
        return [(value * 255 // TORSO_BRIGHTNESS_MAX,) * 3 + (255,) for value in values], next_position
