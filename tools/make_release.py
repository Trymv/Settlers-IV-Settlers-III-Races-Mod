"""Usage: make_release.py <version>

Makes the zip for players in dist: plugin, race descriptions, tools, and the parts of Python that the tools need.
"""
import glob
import os
import py_compile
import shutil
import sys
import tempfile
import zipfile

ROOT_DIRECTORY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RELEASE_NAME = "Settlers-IV-Settlers-III-Races-Mod"
PYTHON_LIBRARY = f"python{sys.version_info.major}{sys.version_info.minor}"
PYTHON_FILES = ("python.exe", PYTHON_LIBRARY + ".dll", "vcruntime140.dll", "LICENSE.txt")
PYTHON_MODULES = ("_elementtree.pyd", "pyexpat.pyd", "_multiprocessing.pyd", "_socket.pyd", "select.pyd", "_queue.pyd")
UNUSED_PACKAGES = {"test", "idlelib", "tkinter", "turtledemo", "site-packages", "lib2to3", "ensurepip", "distutils",
                   "unittest", "pydoc_data", "sqlite3", "curses", "msilib", "asyncio", "venv", "__pycache__"}
# With this file Python ignores any other Python on the player's computer.
SEARCH_PATHS = f"{PYTHON_LIBRARY}.zip\n.\n..\\tools\n"
PLAYER_DOCUMENTS = ("README.md", "LICENSE", "CHANGELOG.md")


def copy_mod(release_directory):
    shutil.copy(os.path.join(ROOT_DIRECTORY, "dist", "CustomRaces.asi"), release_directory)
    for name in PLAYER_DOCUMENTS:
        shutil.copy(os.path.join(ROOT_DIRECTORY, name), release_directory)
    for path in glob.glob(os.path.join(ROOT_DIRECTORY, "installer", "*.cmd")):
        shutil.copy(path, release_directory)
    os.mkdir(os.path.join(release_directory, "installer"))
    shutil.copy(os.path.join(ROOT_DIRECTORY, "installer", "CustomRaces.ini"),
                os.path.join(release_directory, "installer"))
    for name in ("races", "tools"):
        shutil.copytree(os.path.join(ROOT_DIRECTORY, name), os.path.join(release_directory, name),
                        ignore=shutil.ignore_patterns("__pycache__"))


def copy_python(runtime_directory):
    os.mkdir(runtime_directory)
    for name in PYTHON_FILES:
        shutil.copy(os.path.join(sys.base_prefix, name), runtime_directory)
    for name in PYTHON_MODULES:
        shutil.copy(os.path.join(sys.base_prefix, "DLLs", name), runtime_directory)
    with open(os.path.join(runtime_directory, PYTHON_LIBRARY + "._pth"), "w", encoding="ascii") as path_file:
        path_file.write(SEARCH_PATHS)
    write_library(os.path.join(sys.base_prefix, "Lib"), os.path.join(runtime_directory, PYTHON_LIBRARY + ".zip"))


def write_library(library_directory, zip_path):
    with tempfile.TemporaryDirectory() as work_directory, \
            zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as library:
        compiled_path = os.path.join(work_directory, "compiled.pyc")
        for directory, subdirectories, names in os.walk(library_directory):
            subdirectories[:] = sorted(set(subdirectories) - UNUSED_PACKAGES)
            for name in sorted(filter(lambda file_name: file_name.endswith(".py"), names)):
                path = os.path.join(directory, name)
                relative_path = os.path.relpath(path, library_directory)
                # The given name keeps folders of this computer out of the compiled file.
                py_compile.compile(path, compiled_path, dfile=relative_path, doraise=True,
                                   invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH)
                library.write(compiled_path, relative_path + "c")


def zip_directory(directory, zip_path):
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(glob.glob(os.path.join(directory, "**", "*"), recursive=True)):
            if os.path.isfile(path):
                archive.write(path, os.path.join(RELEASE_NAME, os.path.relpath(path, directory)))


def main():
    zip_path = os.path.join(ROOT_DIRECTORY, "dist", f"{RELEASE_NAME}-{sys.argv[1]}.zip")
    with tempfile.TemporaryDirectory() as work_directory:
        release_directory = os.path.join(work_directory, "mod")
        os.mkdir(release_directory)
        copy_mod(release_directory)
        copy_python(os.path.join(release_directory, "runtime"))
        zip_directory(release_directory, zip_path)
    print(zip_path)


if __name__ == "__main__":
    main()
