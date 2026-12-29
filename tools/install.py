"""Builds the race packs from the player's own games and installs them with the plugin.

Usage: install.py [--settlers3 <folder>] [--settlers4 <folder>] [--uninstall]
"""
import argparse
import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile
import winreg
from build_race_pack import RacePackBuilder, read_race
from checksums import get_sha256

ROOT_DIRECTORY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGIN_FILE = "CustomRaces.asi"
RACES_DIRECTORY = "CustomRaces"
SETTINGS_FILE = "CustomRaces.ini"
PACK_EXTENSION = ".s4race"
GAME_PROGRAM = "S4_Main.exe"
UBISOFT_INSTALLS_KEY = r"SOFTWARE\Ubisoft\Launcher\Installs"
# The usual names of the folders, which the plugin also expects.
SETTLERS3_FOLDER = "thesettlers3"
# Windows programs without Unicode support read settings in this encoding.
SETTINGS_ENCODING = "mbcs"


class InstallError(Exception):
    """A problem that the player can solve, with a text for the player."""


class Game:
    def __init__(self, name, ubisoft_number, expected_files):
        self.name = name
        self.ubisoft_number = ubisoft_number
        self.expected_files = expected_files

    def is_in(self, directory):
        return all(os.path.exists(os.path.join(directory, name)) for name in self.expected_files)


SETTLERS3 = Game("The Settlers III", "11784", ("GFX", "SND"))
SETTLERS4 = Game("The Settlers IV", "11785", (GAME_PROGRAM, "Gfx", "GameData"))


def read_ubisoft_directory(game):
    """The folder that Ubisoft Connect remembers, or an empty text."""
    try:
        access = winreg.KEY_READ | winreg.KEY_WOW64_32KEY
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, UBISOFT_INSTALLS_KEY + "\\" + game.ubisoft_number, 0,
                            access) as key:
            return winreg.QueryValueEx(key, "InstallDir")[0]
    except OSError:
        return ""


def find_game(game, given_directory):
    directory = given_directory or read_ubisoft_directory(game)
    while not game.is_in(directory):
        print(f"\n{game.name} was not found{' in ' + directory if directory else ''}.")
        directory = input(f"Paste the folder of {game.name} here, or press Enter to stop: ").strip().strip('"')
        if not directory:
            raise InstallError(f"The mod needs {game.name} (History Edition) on this computer.")
    directory = os.path.abspath(directory)
    print(f"{game.name}: {directory}")
    return directory


def check_game_is_closed():
    programs = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {GAME_PROGRAM}"], capture_output=True).stdout
    if GAME_PROGRAM.encode() in programs:
        raise InstallError("The Settlers IV is running. Close the game and start this again.")


def check_is_writable(directory):
    try:
        with tempfile.TemporaryFile(dir=directory):
            pass
    except OSError as error:
        raise InstallError("Windows doesn't allow changes in the game folder. Right click the file you started and "
                           "choose 'Run as administrator'.") from error


def find_unknown_files(known_files, directories):
    """Game files that are missing or differ from the version the mod was tested with."""
    unknown_files = []
    for game, directory in directories.items():
        for name, checksum in known_files[game].items():
            path = os.path.join(directory, name)
            if not os.path.exists(path) or get_sha256(path) != checksum:
                unknown_files.append(path)
    return unknown_files


def confirm_unknown_files(unknown_files):
    print("\nThese game files are missing or differ from the version the mod was tested with:")
    print("\n".join("  " + path for path in unknown_files))
    print("The mod may not work, or may look wrong. Without the mod nothing in the game changes.")
    if input("Type yes to install it anyway, or press Enter to stop: ").strip().lower() != "yes":
        raise InstallError("Stopped. Nothing was installed.")


def find_race_paths():
    """A race is a JSON file with a base race; the others describe parts of a race."""
    paths = sorted(glob.glob(os.path.join(ROOT_DIRECTORY, "races", "*.json")))
    return [path for path in paths if "baseRace" in read_json(path)]


def read_json(path):
    with open(path, encoding="utf-8") as file:
        return json.load(file)


def read_known_files(race_path):
    path = os.path.splitext(race_path)[0] + "_files.json"
    return read_json(path) if os.path.exists(path) else {"pack": None, "settlers3": {}, "settlers4": {}}


def get_pack_name(race_path):
    return os.path.splitext(os.path.basename(race_path))[0] + PACK_EXTENSION


def is_pack_installed(race_path, expected_checksum, races_directory):
    path = os.path.join(races_directory, get_pack_name(race_path))
    return os.path.exists(path) and get_sha256(path) == expected_checksum


def build_pack(race_path, directories):
    """Returns the path of the finished pack, which is not in the game folder yet."""
    print(f"\nBuilding {get_pack_name(race_path)} from your games. This takes several minutes, and only once.")
    builder = RacePackBuilder(read_race(race_path), os.path.join(directories["settlers3"], "GFX"),
                              os.path.join(directories["settlers4"], "Gfx"))
    pack_path = os.path.join(ROOT_DIRECTORY, "build", get_pack_name(race_path))
    pack = builder.build()
    os.makedirs(os.path.dirname(pack_path), exist_ok=True)
    with open(pack_path, "wb") as pack_file:
        pack_file.write(pack)
    return pack_path


def prepare_pack(race_path, directories, races_directory):
    """The path of a new pack, or None if the game folder has the right one."""
    known_files = read_known_files(race_path)
    unknown_files = find_unknown_files(known_files, directories)
    if unknown_files:
        confirm_unknown_files(unknown_files)
    elif is_pack_installed(race_path, known_files["pack"], races_directory):
        print(f"\n{get_pack_name(race_path)} is already up to date.")
        return None
    pack_path = build_pack(race_path, directories)
    if get_sha256(pack_path) == known_files["pack"]:
        print("Checked: exactly the same as the tested version.")
    else:
        print("Note: this pack differs from the tested version.")
    return pack_path


def install_settings(races_directory, settlers3_directory):
    """Keeps the player's settings, and names the Settlers III folder where the plugin wouldn't find it."""
    settings_path = os.path.join(races_directory, SETTINGS_FILE)
    if not os.path.exists(settings_path):
        shutil.copyfile(os.path.join(ROOT_DIRECTORY, "installer", SETTINGS_FILE), settings_path)
    usual_directory = os.path.join(races_directory, "..", "..", SETTLERS3_FOLDER)
    with open(settings_path, encoding=SETTINGS_ENCODING) as settings_file:
        names_directory = "[paths]" in settings_file.read().lower()
    if not names_directory and not is_same_directory(usual_directory, settlers3_directory):
        with open(settings_path, "a", encoding=SETTINGS_ENCODING) as settings_file:
            settings_file.write(f"\n[Paths]\nSettlers3={settlers3_directory}\n")


def is_same_directory(first, second):
    return os.path.exists(first) and os.path.samefile(first, second)


def find_plugin():
    """The plugin lies beside the installer in the zip for players, and in dist after building it."""
    paths = [os.path.join(ROOT_DIRECTORY, PLUGIN_FILE), os.path.join(ROOT_DIRECTORY, "dist", PLUGIN_FILE)]
    found_paths = [path for path in paths if os.path.exists(path)]
    if not found_paths:
        raise InstallError(f"{PLUGIN_FILE} is missing. Extract the whole zip file again. If it disappears, "
                           "your antivirus program may have removed it.")
    return found_paths[0]


def install(settlers3_directory, settlers4_directory):
    # Looked up first, because building the packs takes minutes.
    plugin_path = find_plugin()
    races_directory = os.path.join(settlers4_directory, RACES_DIRECTORY)
    directories = {"settlers3": settlers3_directory, "settlers4": settlers4_directory}
    pack_paths = [prepare_pack(race_path, directories, races_directory) for race_path in find_race_paths()]
    # Building takes minutes, so the game may have been started in the meantime.
    check_game_is_closed()
    os.makedirs(races_directory, exist_ok=True)
    for pack_path in filter(None, pack_paths):
        shutil.copyfile(pack_path, os.path.join(races_directory, os.path.basename(pack_path)))
    install_settings(races_directory, settlers3_directory)
    shutil.copyfile(plugin_path, os.path.join(settlers4_directory, PLUGIN_FILE))
    print("\nDone. Start The Settlers IV and choose the new race in the game settings, next to the Romans.")


def uninstall(settlers4_directory):
    """Removes only files of the mod, and the folder if nothing else is in it."""
    races_directory = os.path.join(settlers4_directory, RACES_DIRECTORY)
    paths = [os.path.join(settlers4_directory, PLUGIN_FILE)]
    for pattern in ("*" + PACK_EXTENSION, "*.ini", "*.log"):
        paths += glob.glob(os.path.join(glob.escape(races_directory), pattern))
    for path in filter(os.path.exists, paths):
        os.remove(path)
    if os.path.isdir(races_directory) and not os.listdir(races_directory):
        os.rmdir(races_directory)
    print("\nThe mod is removed. Games saved with an extra race continue as Romans.")


def parse_arguments():
    parser = argparse.ArgumentParser(description="Installs the extra races for The Settlers IV.")
    parser.add_argument("--settlers3", default="", help="folder of The Settlers III")
    parser.add_argument("--settlers4", default="", help="folder of The Settlers IV")
    parser.add_argument("--uninstall", action="store_true", help="remove the mod")
    return parser.parse_args()


def run(arguments):
    check_game_is_closed()
    settlers4_directory = find_game(SETTLERS4, arguments.settlers4)
    check_is_writable(settlers4_directory)
    if arguments.uninstall:
        uninstall(settlers4_directory)
    else:
        install(find_game(SETTLERS3, arguments.settlers3), settlers4_directory)


def main():
    # The builder keeps finished buildings below the current folder, so a second try is faster.
    os.chdir(ROOT_DIRECTORY)
    try:
        run(parse_arguments())
    except InstallError as error:
        print(f"\n{error}")
        sys.exit(1)


if __name__ == "__main__":
    main()
