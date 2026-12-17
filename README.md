<p align="center">
  <img src="resources/icons/app.svg" width="140" alt="Sunny logo: a smiling sun">
</p>

<h1 align="center">Sunny ☀️</h1>

<p align="center">
  <b>A Nintendo DS emulator for Windows, with the interface I actually wanted.</b><br>
  melonDS under the hood. Azahar vibes on top.
</p>

---

## Why this exists

I wanted to replay **Pokémon Platinum**. Simple enough, right?

I play 3DS games on [Azahar](https://azahar-emu.org/) and honestly its interface is great.
Open it and your games are just *there*, with icons in a clean list. Controls are click a
button, press a key, done. Speed limit and turbo are one hotkey away, and the status bar tells
you exactly how fast things are running.

Then I went to play DS games on [melonDS](https://melonds.kuribo64.net/). Its emulation is
**excellent**. It's accurate, fast, and runs Platinum beautifully. But the interface never
clicked for me. It didn't feel like Azahar, and once you're used to Azahar, everything else feels
a bit off.

So I did the obvious (slightly unhinged) thing: **I kept melonDS's engine and built my own
Azahar-style app around it.**

That's Sunny. All the DS emulation is melonDS doing what it does best. Everything you see and click
is new: the game list, the menus, the controls screen, the layouts and the speed tools.

## What you get

**⚡ Speed, first and foremost**
- Speed limit you can set to any percentage, and **Ctrl+Z** to uncap it entirely
- **Turbo** on Tab, hold or toggle, at whatever speed you like (default 400%). Grinding the
  Elite Four just got a lot shorter.
- **10 save-state slots** plus a quick slot, each showing when you saved it
- Azahar-style status bar: `Speed: 100%  ·  Game: 60 FPS  ·  Frame: 16.7 ms`

**📚 A game list that feels like home**
- Add a folder and your games appear with their **real icons and titles**, read straight from the ROMs
- Filter bar, play-time tracking, recent files and right-click menus
- Works with `.nds`, `.zip` and `.7z`

**🎮 Controls the Azahar way**
- Click a button, press a key (or a gamepad button), done
- Multiple profiles, full gamepad support, and the left stick can drive the D-pad
- A Hotkeys tab to rebind everything

**🖥️ Screen layouts**
- Default (stacked), Single Screen, Large Screen and Side by Side
- Swap screens (F9), cycle layouts (F10), rotate, fullscreen (F11)
- Touch input lands in the right spot whichever layout you're in

> **Bring your own games.** Sunny ships with no games, BIOS or firmware. Dump your own cartridges.
> melonDS's built-in FreeBIOS means you don't need BIOS files to boot.

## Getting started

1. Open **Sunny.exe**.
2. Double-click the big **"add a new folder"** area and point it at your ROMs.
3. Double-click a game. That's it.

You can also drag a ROM onto the window or use **File > Load File…** (Ctrl+O).

In-game saves (`.sav`) live next to your ROM by default. Save states, screenshots and settings
live in `%APPDATA%\Sunny` (**File > Open Sunny Folder**). Want it portable? Make a folder called
`user` next to `Sunny.exe` and Sunny will keep everything in there instead.

## Default controls

| DS button | Key         |
|-----------|-------------|
| D-pad     | Arrow keys  |
| A / B     | X / Z       |
| X / Y     | S / A       |
| L / R     | Q / W       |
| Start     | Enter       |
| Select    | Right Shift |
| Touch     | Left-click on the bottom screen |

## Default hotkeys

| Action                    | Key                     |
|---------------------------|-------------------------|
| Limit Speed (toggle)      | Ctrl+Z                  |
| Turbo (hold or toggle)    | Tab                     |
| Quick Save / Quick Load   | Ctrl+C / Ctrl+V         |
| Save / Load selected slot | F1 / F2                 |
| Next / previous slot      | F3 / Shift+F3           |
| Select slot 1–10          | Ctrl+Shift+1 … 0        |
| Pause / Stop / Restart    | F4 / F5 / F6            |
| Swap Screens              | F9                      |
| Cycle Screen Layout       | F10                     |
| Fullscreen / Exit         | F11 / Esc               |
| Load File                 | Ctrl+O                  |
| Filter Bar                | Ctrl+F                  |
| Screenshot                | Ctrl+P                  |
| Configure                 | Ctrl+,                  |

Everything is rebindable under **Emulation > Configure…**.

## Building it yourself

You'll need [MSYS2](https://www.msys2.org/) (`winget install MSYS2.MSYS2`). Open the **UCRT64** shell and run:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,SDL2,libarchive,enet,zstd,faad2,qt6-base,qt6-svg,qt6-tools}

git clone --recursive https://github.com/SathwikChiluveru/sunny.git
cd sunny
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build   # optional: run the tests
```

`build/Sunny.exe` only runs from inside the MSYS2 shell. To get a standalone folder you can
double-click, run `windeployqt6` on it and copy the MSYS2 DLLs it needs alongside.

## Under the hood

- **Engine:** [melonDS](https://github.com/melonDS-emu/melonDS) 1.1, linked as a library (git
  submodule), with the JIT on and the threaded software renderer
- **App:** C++20 and Qt 6 Widgets, with SDL2 for gamepads and audio and libarchive for zipped ROMs
- **Tests:** QtTest suites cover layouts and touch mapping, frame pacing, ROM header parsing,
  bindings and save-state paths

## Credits & thanks

- **[melonDS](https://github.com/melonDS-emu/melonDS)** by Arisotura and contributors. Sunny
  would be nothing without it. Every frame you see is melonDS's work. Go star it.
- **[Azahar](https://azahar-emu.org/)** for setting the bar on what an emulator interface should
  feel like. Sunny copies its *layout and workflow*. No Azahar code, name or artwork is used.
- Qt, SDL2 and libarchive.

## License

GPL-3.0-or-later, same family as melonDS. See [LICENSE](LICENSE).
"Nintendo DS" and "Pokémon" are trademarks of Nintendo. Sunny is a fan project and is not
affiliated with Nintendo, melonDS or Azahar.
