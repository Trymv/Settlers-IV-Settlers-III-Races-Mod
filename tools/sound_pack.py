"""The sounds and music of a race.

Layout: sound count, then per sound: number of the Settlers IV sound, alternative count, and per alternative
the size and data of a WAV file. Then the music track count, and per track two texts, each with its length first:
the file name of the original track, and the path of the new one inside the Settlers III folder.
"""
import os
import struct

# In the order of the numbers inside Settlers IV, without the "SOUND_" in front.
SOUND_NAMES = """
NO_SOUND AMB_BIRD AMB_CRUSHBIGHOUSE AMB_CRUSHSMALLHOUSE BUILD_DIG BUILD_HAMMER GUI_BUILDBUTTONDOWN
GUI_BUILDBUTTONUP GUI_MAINBUTTONDOWN GUI_MAINBUTTONUP GUI_SUBBUTTONDOWN GUI_SUBBUTTONUP WORK_AXE
WORK_PICKAXE WORK_PLANT WORK_FARMERSEED WORK_FARMERHARVEST WORK_GETWATER FIGHT_SWORD FIGHT_BOW
WORK_MILLDRIVE WORK_MELT_DOOR WORK_MELT WORK_SAWMILL WORK_HEAL ANIMAL_SEAGUL ANIMAL_BEAR ANIMAL_BUG
ANIMAL_FISH ANIMAL_DOLPHIN ANIMAL_DUG ANIMAL_DONKEY ANIMAL_JAGUAR ANIMAL_SHEEP ANIMAL_PIG AMB_OCEAN
AMB_RIVER WORK_GEOLOGIST WORK_GEOLOGIST_FOUND WORK_SMITH_HAMMER WORK_SMITH_COOL FIGHT_DIE
WORK_LOOKOUTTOWER WORK_FISHER_RODOUT WORK_FISHER_RODIN WORK_FISHER_CATCH IDLE_SNIFF AMB_RAIN
AMB_FIRE FIGHT_FIREBALL WORK_MINER AMB_THUNDER MISC_BELL AMB_BEES MISC_HEAL MAGIC_MAGIC01
MAGIC_MAGIC02 MAGIC_MAGIC03 MAGIC_MAGIC04 MAGIC_MAGIC05 MAGIC_FRIGHTENSOLDIERS AMB_WIND
MAGIC_THORSHAMMER MAGIC_TELEPORT MAGIC_SMELTSNOW MAGIC_GIFTOFGOD MAGIC_FERTILITY MAGIC_CHANGEGOOD
MAGIC_BARBARIAN ANIMAL_BURN MAGIC_BLOODRUSH MAGIC_STONECURSE MAGIC_DEFENSESHIELD
MAGIC_INCREASEANIMALS MAGIC_FOODFISH MAGIC_JUPITERS_LIGTHNING GUI_BELL01 GUI_BELL02 GUI_HEAL01
GUI_HEAL02 AMB_DESERT MAGIC_RAISERANK MAGIC_FREEZESOLDIERS MAGIC_REFRESHRESOURCES
MAGIC_PUNISHSOLDIERS AMB_IMPACTTARGET AMB_IMPACTWATER IDLE_NEWSPAPER CRUSH_SMALLBUILDING
CRUSH_BIGBUILDING AMB_ATTACKBIGBUILDING AMB_ATTACKSMALLBUILDING AMB_WATERHITATARGET MAGIC_SLAVE
GUI_CLICK01 GUI_CLICK02 WORK_TREEFALL MAGIC_DARKDRY MAGIC_MAGICDOOR MAGIC_MANAKOPTERTURN
MAGIC_MANAKOPTERROTOR EFFECTS_MANAKOPTEREXPLODE FIGHT_BACKPACKCATAPULTIST FIGHT_WARMACHINEBALLIST
EFFECTS_EXPLOSIONAMMOMAKER AMB_HORN AMB_SNORE WORK_SUNFLOWER AMB_MAGICSTONES
""".split()
SOUND_NAME_PREFIX = "SOUND_"
SOUND_LIST_OFFSET = 0x24
# Every sound starts with its size, a WAVE format of 16 bytes and some empty bytes.
SOUND_HEADER_SIZE = 32
WAVE_FORMAT_OFFSET = 4
WAVE_FORMAT_SIZE = 16


def encode_sounds(settings, settlers3_directory):
    """The Settlers III folder is the one above its graphics."""
    with open(os.path.join(settlers3_directory, "..", settings["soundFile"]), "rb") as sound_file:
        sound_data = sound_file.read()
    sounds = [encode_sound(sound_data, name, number) for name, number in settings["sounds"].items()]
    tracks = [encode_text(original) + encode_text(path) for original, path in settings["music"].items()]
    return struct.pack("<I", len(sounds)) + b"".join(sounds) + struct.pack("<I", len(tracks)) + b"".join(tracks)


def encode_sound(sound_data, name, settlers3_number):
    waves = read_alternatives(sound_data, settlers3_number)
    record = struct.pack("<2I", SOUND_NAMES.index(name.removeprefix(SOUND_NAME_PREFIX)), len(waves))
    return record + b"".join(struct.pack("<I", len(wave)) + wave for wave in waves)


def read_alternatives(sound_data, number):
    """The game picks one of several recordings, so that hammers don't all sound the same."""
    list_offset = struct.unpack_from("<I", sound_data, SOUND_LIST_OFFSET + 4 * number)[0]
    count = struct.unpack_from("<I", sound_data, list_offset)[0]
    return [create_wave(sound_data, offset) for offset in struct.unpack_from(f"<{count}I", sound_data, list_offset + 4)]


def create_wave(sound_data, offset):
    size = struct.unpack_from("<I", sound_data, offset)[0]
    wave_format = sound_data[offset + WAVE_FORMAT_OFFSET:offset + WAVE_FORMAT_OFFSET + WAVE_FORMAT_SIZE]
    samples = sound_data[offset + SOUND_HEADER_SIZE:offset + size]
    content = b"WAVE" + create_chunk(b"fmt ", wave_format) + create_chunk(b"data", samples)
    return create_chunk(b"RIFF", content)


def create_chunk(name, content):
    return name + struct.pack("<I", len(content)) + content


def encode_text(text):
    encoded = text.encode("ascii")
    return struct.pack("<I", len(encoded)) + encoded
