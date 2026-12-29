"""Usage: make_settlers4_sheet.py <Gfx directory> <file number> <output png>"""
import sys
from png_image import create_contact_sheet
from settlers4_graphics import Settlers4GraphicsFile

graphics = Settlers4GraphicsFile(sys.argv[1], sys.argv[2])
images = []
for job_index in range(len(graphics.job_offsets)):
    directions = [d for d in graphics.get_direction_indexes(job_index) if graphics.direction_offsets[d]]
    frame_counts = [len(graphics.get_frame_indexes(direction)) for direction in directions]
    image = None
    if directions and frame_counts[0] > 0:
        first_frame = graphics.get_frame_indexes(directions[0])[0]
        header = graphics.read_frame_header(first_frame)
        print(job_index, "frames per direction", frame_counts, "w,h,left,top", header[:4], "type", header[4])
        image = graphics.read_frame(first_frame, job_index)
    images.append(image)
create_contact_sheet(images, 10, 230, 230).save(sys.argv[3])
