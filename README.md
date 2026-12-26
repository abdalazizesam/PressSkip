# PressSkip

A tiny Windows app that presses one controller button over and over, so you can skip menus, replays and cutscenes in offline games without holding the controller.

![PressSkip window](docs/screenshot.png)

- One file, under 2 MB. Nothing to configure.
- Presses A/✕, B/○, X/□, Y/△ or Start, every 0.5 to 10 seconds.
- Can press Enter, Space or Esc on the keyboard instead.
- **F8** starts and stops it from inside the game.
- 12 languages: English, العربية, Español, Français, Deutsch, Português, Italiano, Türkçe, Русский, Indonesia, 简体中文, 日本語.

## How to use

1. Download `PressSkip.exe` from the **Releases** page.
2. Open it **before** the game. Many games only look for controllers when they start.
3. Press **START**. The first time, it offers to install the free ViGEmBus driver, which Windows needs for a virtual controller. The installer is inside the app, so no internet is needed.
4. Open the game and press **F8** to start or stop.

## If it doesn't work

| Problem | What to do |
|---|---|
| "Windows protected your PC" | The app is not code-signed. Choose **More info**, then **Run anyway**. |
| Smart App Control blocks it | Smart App Control has no per-app exception, so the app cannot run while it is on. Turning it off lowers protection for the whole PC, so decide with care. |
| The game ignores the presses | Close the game, unplug your real controller, open PressSkip, then open the game. |
| Still ignored, on Steam | Game **Properties > Controller > Disable Steam Input**, then restart the game. |
| F8 does nothing | Another app may be using F8. PressSkip then picks F9, F10 or F11 and shows which one. |
| Keyboard keys do nothing | The game must be the active window. If it runs as administrator, run PressSkip as administrator too. |

**Works on:** Windows 7 to 11, 32-bit and 64-bit. On Windows on ARM only the keyboard keys work. It does not run on consoles.

## Use it offline only

Automatic pressing can break the rules of online games and get an account banned. That can include matches against the computer in games tied to an online account. Check the game's terms first.

## Build it yourself

On Linux or WSL:

```sh
sudo apt install gcc-mingw-w64-i686
sh source/build.sh
```

The result is `source/PressSkip.exe`. To add or fix a translation, edit `source/lang.h`.

## Uninstall

Delete `PressSkip.exe` and the folder `%LOCALAPPDATA%\PressSkip`. Remove **ViGEmBus** from Windows' installed apps if no other program uses it.

## License

PressSkip is under the [MIT License](LICENSE). It includes ViGEmBus and ViGEmClient by Nefarius, under [their own licenses](source/LICENSES.txt). ViGEmBus is no longer developed by its author.
