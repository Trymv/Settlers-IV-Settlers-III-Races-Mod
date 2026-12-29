# Settlers III races for The Settlers IV

An unofficial mod for **The Settlers IV: History Edition**. It adds races from The Settlers III as extra races that play
by the rules of The Settlers IV. No race is replaced, and no original game file is changed.

The first extra race is the **Egyptians**. The mod can hold any number of races.

## What it does

- **Egyptians** in the race menu, for you and for computer players, also when you choose a random race.
  They have their own buildings, settlers, soldiers, ships, goods, menu pictures, sounds and music.
- They are based on the Romans, with differences: they build on desert and plant palms, brew beer instead of making wine,
  keep pigs instead of sheep, and have their own prices, four own priest spells, and medics with a ranged attack.
- **Smarter computer players, of every race:** with a larger army they build up to three big towers side by side and
  put archers and swordsmen in them.
- Repairs a fault of the game: in the game settings, changing your place (for example from 1 to 3) without a network
  connection locked the menu.

## What you need

- Windows 10 or 11.
- **The Settlers IV: History Edition**, version 2.50.1516.0 (Ubisoft Connect).
- **The Settlers III: History Edition** (Ubisoft Connect). The pictures, sounds and music of the extra races come from
  your own copy, so the mod can't be installed without it.

You don't need to install anything else.

## Install

1. Close The Settlers IV.
2. Download `Settlers-IV-Settlers-III-Races-Mod-<version>.zip` from the
   [releases](https://github.com/Trymv/Settlers-IV-Settlers-III-Races-Mod/releases). Take that file, not "Source code".
3. Right click the zip, choose **Extract All**, and open the extracted folder.
4. Double click **Install.cmd**.
   - Windows may warn about an unknown publisher, because the mod isn't signed. **More info** and **Run anyway** continue.
     Only do this with a file from the page above.
   - It finds both games by itself. If it can't, it asks you to paste their folders.
   - It then builds the race from your own games. That took 4 minutes on a fast computer and can take much longer on
     others. The computer is busy meanwhile. This only happens once per version.
5. Wait for **Done**, then start the game.

**Play:** choose a map, and in the game settings click the arrows at the race symbol until you see the striped pharaoh
headdress. It comes between the question mark (random) and the Roman helmet.

**Update:** install the new version the same way, over the old one. Your settings are kept.

**Uninstall:** close the game and double click **Uninstall.cmd**. Games saved with an extra race continue as Romans.

## If something goes wrong

- **"Windows doesn't allow changes in the game folder":** right click `Install.cmd` and choose *Run as administrator*.
- **It says that game files differ:** your game has another version or language, or another mod changed it. You can go on, but it is untested.
- **The race isn't in the menu:** open `CustomRaces\CustomRaces.log` in the folder of The Settlers IV. "Unsupported game
  version, plugin inactive" means that the game was updated and the mod needs an update too. The game itself then runs unchanged.
- **Antivirus:** the game loads the mod as a plugin (`CustomRaces.asi`), which some programs find suspicious.
  The whole source code is here, so you can build it yourself.

## Known limits

- Network games are untested. Every player would need the mod, and other computers show an Egyptian player as Roman.
- Only the Ubisoft Connect versions in English have been tested.
- Carts, donkeys and the waves in front of ships are still Roman.
- Renaming a saved game makes the mod forget which players had an extra race. `CustomRaces\CustomRaces.ini` can name them again.

## No game files are included

This project contains only its own code and descriptions such as "take this picture, enlarge it and colour it gold".
It contains no pictures, sounds or music of the games. The installer makes those on your computer, from the games you own,
for your own use. Please don't share the finished `.s4race` files, because they contain material that belongs to Ubisoft.

The Settlers is a trademark of Ubisoft Entertainment. This project is not made, supported or approved by Ubisoft.
Mods change how the game runs, so use it at your own risk, and see Ubisoft's terms of use.

## Build it yourself

You need Visual Studio 2022 with C++ for desktop, and Python 3.9 or later.

```
build.cmd
python tools\install.py
```

`check.ps1 -Game <folder of The Settlers IV>` builds and runs the tests against the game's own code, without starting the
game. `tools\make_release.py <version>` makes the zip for players.

| Folder | Content |
| --- | --- |
| `races` | One JSON file per race, with files for its units and sounds, and the checksums of the game files it was tested with |
| `tools` | Reads the graphics of both games, builds the race file (`build_race_pack.py`) and installs it (`install.py`) |
| `plugin` | The plugin that brings the races into the running game (C++) |
| `tests` | Tests of the plugin and of finished race files |

### Add a race

Copy `races\egyptian.json` and the files it names, change them, and run the installer: it builds every race it finds in
`races`. `tools\make_settlers3_sheet.py` and `make_settlers4_sheet.py` draw overviews of the games' pictures, and
`fit_buildings.py` suggests the size and place of buildings.

## Licence

The mod's own code is under the [MIT License](LICENSE). The zip for players also contains parts of Python, under the
licence in `runtime\LICENSE.txt`.
