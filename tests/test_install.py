"""Tests of the installer with small made-up game folders. Run: python -m unittest tests/test_install.py"""
import contextlib
import io
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import install


def write_file(path, text=""):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="ascii") as file:
        file.write(text)


def read_file(path):
    with open(path, encoding=install.SETTINGS_ENCODING) as file:
        return file.read()


class InstallTest(unittest.TestCase):
    def setUp(self):
        work_directory = tempfile.TemporaryDirectory()
        self.addCleanup(work_directory.cleanup)
        self.root = work_directory.name
        self.settlers4 = os.path.join(self.root, "games", "thesettlers4")
        self.settlers3 = os.path.join(self.root, "games", "thesettlers3")
        for name in ("S4_Main.exe", "Gfx/1.gfx", "GameData/a.xml"):
            write_file(os.path.join(self.settlers4, name), name)
        for name in ("GFX/1.dat", "SND/1.dat"):
            write_file(os.path.join(self.settlers3, name), name)
        self.races = os.path.join(self.settlers4, "CustomRaces")
        self.settings = os.path.join(self.races, "CustomRaces.ini")
        output = contextlib.redirect_stdout(io.StringIO())
        output.__enter__()
        self.addCleanup(output.__exit__, None, None, None)

    def install_settings(self, settlers3):
        os.makedirs(self.races, exist_ok=True)
        install.install_settings(self.races, settlers3)

    def test_finds_only_complete_games(self):
        self.assertEqual(install.find_game(install.SETTLERS4, self.settlers4), self.settlers4)
        with mock.patch("builtins.input", return_value=""), self.assertRaises(install.InstallError):
            install.find_game(install.SETTLERS4, self.settlers3)

    def test_asks_until_the_folder_is_right(self):
        with mock.patch("builtins.input", side_effect=["nowhere", f'"{self.settlers3}"']):
            self.assertEqual(install.find_game(install.SETTLERS3, "wrong"), self.settlers3)

    def test_reports_missing_and_changed_files(self):
        right = install.get_sha256(os.path.join(self.settlers4, "S4_Main.exe"))
        known = {"settlers4": {"S4_Main.exe": right, "Gfx/1.gfx": "other", "Gfx/2.gfx": right}}
        unknown = install.find_unknown_files(known, {"settlers4": self.settlers4})
        self.assertEqual([os.path.basename(path) for path in unknown], ["1.gfx", "2.gfx"])

    def test_unknown_files_need_a_yes(self):
        with mock.patch("builtins.input", return_value=""), self.assertRaises(install.InstallError):
            install.confirm_unknown_files(["1.gfx"])
        with mock.patch("builtins.input", return_value="YES"):
            install.confirm_unknown_files(["1.gfx"])

    def test_new_settings_choose_no_race(self):
        self.install_settings(self.settlers3)
        self.assertNotIn("egyptian", read_file(self.settings))
        self.assertNotIn("[Paths]", read_file(self.settings))

    def test_names_an_unusual_folder_once(self):
        other_folder = os.path.join(self.root, "S\u00f8k")
        os.mkdir(other_folder)
        for _ in range(2):
            self.install_settings(other_folder)
        self.assertEqual(read_file(self.settings).count(f"Settlers3={other_folder}"), 1)

    def test_keeps_settings_of_the_player(self):
        write_file(self.settings, "[Races]\nPlayer1=egyptian\n")
        self.install_settings(self.settlers3)
        self.assertEqual(read_file(self.settings), "[Races]\nPlayer1=egyptian\n")

    def test_running_game_stops_everything(self):
        with mock.patch("subprocess.run", return_value=mock.Mock(stdout=b"S4_Main.exe  1234 Console")), \
                self.assertRaises(install.InstallError):
            install.check_game_is_closed()

    def test_uninstall_removes_only_the_mod(self):
        for name in ("egyptian.s4race", "CustomRaces.ini", "SavedRaces.ini", "CustomRaces.log"):
            write_file(os.path.join(self.races, name))
        write_file(os.path.join(self.settlers4, "CustomRaces.asi"))
        install.uninstall(self.settlers4)
        self.assertEqual(sorted(os.listdir(self.settlers4)), ["GameData", "Gfx", "S4_Main.exe"])

    def test_uninstall_keeps_files_of_the_player(self):
        write_file(os.path.join(self.races, "notes.txt"))
        install.uninstall(self.settlers4)
        self.assertEqual(os.listdir(self.races), ["notes.txt"])


if __name__ == "__main__":
    unittest.main()
