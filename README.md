# Sunny

Sunny is a Nintendo DS emulator for Windows. Its desktop interface follows the layout and
workflow of the Azahar 3DS emulator: a game list home screen, File / Emulation / View / Tools / Help
menus, a Configure dialog with a category list on the left, and a status bar showing speed, FPS and
frame time.

Emulation is done by [melonDS](https://melonds.kuribo64.net/) 1.1, which Sunny uses as a library.
Sunny adds the Qt 6 frontend around it: speed limit and turbo, save-state slots, the game list,
controller mapping and screen layouts.

> **You must dump your own games.** Sunny includes no games, BIOS or firmware files. melonDS's
> built-in FreeBIOS and generated firmware can boot games without BIOS dumps.

## Building (MSYS2 UCRT64)

1. Install [MSYS2](https://www.msys2.org/) (`winget install MSYS2.MSYS2`), then open the **UCRT64** shell.
2. Install the toolchain and libraries:

   ```sh
   pacman -S --needed mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,SDL2,libarchive,enet,zstd,faad2,qt6-base,qt6-svg,qt6-tools,qt6-multimedia}
   ```

3. Clone with the melonDS submodule and build:

   ```sh
   git clone --recursive <repo-url> sunny
   cd sunny
   cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ```

4. Run `build/Sunny.exe`. You can also pass a ROM path: `Sunny.exe "C:\Games\game.nds"`.

Run the unit tests with `ctest --test-dir build`.

## Adding games

- Double-click the "add a new folder" placeholder in the game list (or right-click the list) and
  choose a folder containing your `.nds`, `.zip` or `.7z` dumps. The folder is scanned in the
  background and watched for changes.
- Or use **File > Load File...** (Ctrl+O), pick from **File > Recent Files**, or drag a ROM onto
  the window.

Battery saves (`.sav`) are kept next to the ROM by default; you can change this in
**Emulation > Configure... > General**. Save states, screenshots and settings live in
`%APPDATA%\Sunny` (**File > Open Sunny Folder**). If a folder named `user` exists next to
`Sunny.exe`, Sunny runs in portable mode and stores everything there instead.

## Default controls

| DS button | Key         |
|-----------|-------------|
| D-pad     | Arrow keys  |
| A         | X           |
| B         | Z           |
| X         | S           |
| Y         | A           |
| L         | Q           |
| R         | W           |
| Start     | Enter       |
| Select    | Right Shift |
| Touch     | Left mouse button on the bottom screen |

Gamepads are supported through SDL2. Remap everything in **Emulation > Configure... > Controls**.

## Default hotkeys

| Action                         | Key              |
|--------------------------------|------------------|
| Load File                      | Ctrl+O           |
| Pause / Continue               | F4               |
| Stop                           | F5               |
| Restart                        | F6               |
| Limit Speed (toggle)           | Ctrl+Z           |
| Turbo (hold, or toggle)        | Tab              |
| Quick Save / Quick Load        | Ctrl+C / Ctrl+V  |
| Save / Load selected slot      | F1 / F2          |
| Next / previous slot           | F3 / Shift+F3    |
| Select slot 1-10               | Ctrl+Shift+1 ... Ctrl+Shift+0 |
| Swap Screens                   | F9               |
| Toggle Screen Layout           | F10              |
| Fullscreen                     | F11              |
| Exit Fullscreen                | Esc              |
| Show Filter Bar                | Ctrl+F           |
| Capture Screenshot             | Ctrl+P           |
| Configure                      | Ctrl+,           |

Rebind hotkeys in **Emulation > Configure... > Hotkeys**.

## Credits

- [melonDS](https://github.com/melonDS-emu/melonDS) by Arisotura and contributors: the DS emulation core.
- [Azahar](https://azahar-emu.org/): Sunny's interface layout and workflow follow it. No Azahar
  code, name or artwork is used.
- Qt, SDL2 and libarchive.

## License

Sunny is licensed under the GNU General Public License v3.0 or later. See [LICENSE](LICENSE).
"Nintendo DS" is a trademark of Nintendo; this project is not affiliated with Nintendo.
