"""Usage: record_game_files.py <race json> <Settlers III dir> <Settlers IV dir>

Builds a race from scratch, notes which files of the games it reads, and writes their checksums and that of the finished
pack next to the race, as <race>_files.json. The installer uses them to tell whether a player's games are known ones.
"""
import json
import os
import subprocess
import sys
import tempfile
from checksums import get_sha256

# Python runs a module of this name at the start of every process, also in the workers.
RECORDER = '''
import os, sys

def record(event, arguments):
    if event == "open" and isinstance(arguments[0], str) and not is_recording[0]:
        is_recording[0] = True
        path = os.path.abspath(arguments[0])
        if path.lower().startswith(GAME_DIRECTORIES):
            with open(os.path.join(LOG_DIRECTORY, str(os.getpid())), "a", encoding="utf-8") as log:
                log.write(path + "\\n")
        is_recording[0] = False

is_recording = [False]
GAME_DIRECTORIES = tuple(os.environ["RECORDED_DIRECTORIES"].split("|"))
LOG_DIRECTORY = os.environ["RECORD_LOG_DIRECTORY"]
sys.addaudithook(record)
'''
PLUGIN_HOST = "S4_Main.exe"


def build_and_record(race_path, game_directories, pack_path):
    """Returns the paths of all files that were read from the games."""
    tool_directory = os.path.dirname(os.path.abspath(__file__))
    with tempfile.TemporaryDirectory() as work_directory:
        log_directory = os.path.join(work_directory, "log")
        os.mkdir(log_directory)
        with open(os.path.join(work_directory, "sitecustomize.py"), "w", encoding="utf-8") as recorder_file:
            recorder_file.write(RECORDER)
        environment = {**os.environ, "PYTHONPATH": work_directory, "RECORD_LOG_DIRECTORY": log_directory,
                       "RECORDED_DIRECTORIES": "|".join(path.lower() for path in game_directories)}
        subprocess.run([sys.executable, os.path.join(tool_directory, "build_race_pack.py"), os.path.abspath(race_path),
                        os.path.join(game_directories[0], "GFX"), os.path.join(game_directories[1], "Gfx"), pack_path,
                        os.path.join(work_directory, "preview.png")], env=environment, cwd=work_directory, check=True)
        paths = set()
        for name in os.listdir(log_directory):
            with open(os.path.join(log_directory, name), encoding="utf-8") as log:
                paths.update(log.read().splitlines())
    return paths


def describe_files(paths, directory):
    inside = sorted(path for path in paths if path.lower().startswith(directory.lower()))
    return {os.path.relpath(path, directory).replace("\\", "/"): get_sha256(path) for path in inside}


def main():
    race_path = sys.argv[1]
    settlers3_directory, settlers4_directory = map(os.path.abspath, sys.argv[2:4])
    pack_path = os.path.abspath(os.path.splitext(os.path.basename(race_path))[0] + ".s4race")
    paths = build_and_record(race_path, (settlers3_directory, settlers4_directory), pack_path)
    paths.add(os.path.join(settlers4_directory, PLUGIN_HOST))
    record = {"pack": get_sha256(pack_path), "settlers3": describe_files(paths, settlers3_directory),
              "settlers4": describe_files(paths, settlers4_directory)}
    with open(os.path.splitext(race_path)[0] + "_files.json", "w", encoding="utf-8") as record_file:
        json.dump(record, record_file, indent=2)
        record_file.write("\n")


if __name__ == "__main__":
    main()
