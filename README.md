# Click Keybinds

A [Geode](https://geode-sdk.org) mod for Geometry Dash **2.2091** (Geode **6.1.0**).

Choose which keys click for **Player 1** and **Player 2**, with separate keys for **playing a level** and for the **editor playtest**. **Ctrl works as a key**: left or right, on its own or in a combo like Ctrl+Space.

## Getting the `.geode` file

This folder is the mod's source code. The `.geode` file is built from it. The easiest way needs no installs:

1. Create a new repository on GitHub and push this whole folder to it (including the hidden `.github` folder).
2. Open the repository's **Actions** tab, choose **Build Geode Mod**, and press **Run workflow**. Pushing also starts a build.
3. When the run finishes, open it and download the **Build Output** artifact. Unzip it: `claude.click-keybinds.geode` is inside.

The workflow builds for Windows, macOS and Android and combines them into one file. If one platform fails you still get a file for the others.

To build on your own PC instead, set up the [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli) and the SDK as the Geode docs describe, then run `geode build` in this folder (see [Creating a mod](https://docs.geode-sdk.org/getting-started/create-mod)). The `.geode` file appears in the `build` folder, and is installed for you if you have set up a CLI profile.

## Installing

Put the `.geode` file in the `geode/mods` folder inside your Geometry Dash folder and restart the game.

## Setting your keys

Open Geode's mod list, select **Click Keybinds** and open its settings. There are four key lists:

| Setting | When it clicks |
| --- | --- |
| Player 1 click (in levels) | while playing a level |
| Player 2 click (in levels) | while playing a level |
| Player 1 click (editor playtest) | while a playtest is running in the editor |
| Player 2 click (editor playtest) | while a playtest is running in the editor |

Add a key to a list and press the key you want. To use **Ctrl**, add a key and press Ctrl (use this mod's own settings window for that). All four lists start empty, so nothing changes until you set keys.

## How it behaves

- Your keys are **added to** the game's own click keys. To stop the usual keys clicking too, remove them in the game's own Keybindings screen.
- Keys only act while a level (or editor playtest) is running. Menus, a paused game, a finished level and text boxes are left alone, so editor shortcuts such as Ctrl+C keep working while you build.
- A list can hold several keys; the click stays held until the last of them is released.
- If one key is in both players' lists, it clicks for both. If one list has Space and the other has Ctrl+Space, Ctrl+Space clicks only for the player that has the combo.
- Changes to a key take effect straight away, with no restart.

## Status

Written without a Windows build environment, so it has **not been compiled against the real Geode SDK or run in the game yet**. The key-matching logic was exercised against a stand-in for the Geode API. If the first build fails, the error in the Actions log will point at the line. When the game starts, Geode's log should contain `Click Keybinds is active`.

## Files

- `mod.json`: mod information and the four key settings
- `src/main.cpp`: all of the code
- `.github/workflows/build.yml`: the build workflow
- `about.md`, `changelog.md`, `logo.png`: shown on the mod's page in Geode
