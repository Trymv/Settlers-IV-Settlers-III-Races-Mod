"""Usage: make_settlers3_sheet.py <graphics file> <output png>"""
import sys
from png_image import create_contact_sheet
from settlers3_graphics import Settlers3GraphicsFile

graphics = Settlers3GraphicsFile(sys.argv[1])
first_frames = []
for sequence_index in range(len(graphics.sequence_offsets)):
    frame_offsets = graphics.read_frame_offsets(sequence_index)
    headers = [graphics.read_frame_header(offset) for offset in frame_offsets]
    print(sequence_index, headers[:4])
    first_frames.append(graphics.read_frame(frame_offsets[0]) if frame_offsets else None)
create_contact_sheet(first_frames, 10, 200, 200).save(sys.argv[2])
