# Clonk Planet Linux Port

This is a port of Clonk Planet (originally released in 1999-2000 by RedWolf Design) to Linux (and any modern OS really). It includes the C4Engine and a launcher (thank you RedWolf that you published **ONLY** the engine source and not the launcher, so i had to create it from 0). All gameplay features work as far as I have tested, so playing normally should work fine. Things might be broken - if you find any crashes or other issues please open an issue.

## Screenshots
<p align="center">
  <img width="48%" alt="FrameTee Editor View" src="https://github.com/user-attachments/assets/b2fa7914-18f6-45ee-bbcb-7d6417425e0c" />
  <img width="48%" alt="Skin Browser" src="https://github.com/user-attachments/assets/684b09a2-88a3-4f6a-b10b-de7b6a76262b" />
  <img width="48%" alt="Controls" src="https://github.com/user-attachments/assets/df896463-5ffa-4e4f-9561-2b18dad4416b" />
</p>

## Download

Ready to play builds for Linux and Windows are on the [releases page](../../releases): extract the archive
and run `clonk_launcher` (`clonk_launcher.exe`). The game folder is written to (players, savegames), so
extract it somewhere writable. The Linux build needs glibc 2.35 or newer.
Alt+Enter switches between the window and full screen during the game.

## Building on Linux

You need a C++17 compiler, CMake, OpenGL, GLFW3, GLEW, Freetype2 and zlib.

On Ubuntu/Debian:

```sh
apt-get install cmake build-essential libgl1-mesa-dev libglew-dev libglfw3-dev libfreetype-dev zlib1g-dev
```

On Arch Linux:

```sh
pacman -S --needed base-devel cmake glew glfw freetype2 zlib
```

Build:
```
cmake -B build -S .
cmake --build build -j$(nproc)
```


## Building on Windows

Windows builds use the MinGW-w64 toolchain of [MSYS2](https://www.msys2.org/) (MSVC is not supported: the engine relies on the POSIX functions of MinGW). In the MSYS2 UCRT64 shell:

```sh
pacman -S --needed zip mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,glfw,glew,freetype,zlib}
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## How to Run

* Run Launcher:
  `./build/clonk_launcher`

* Host a lobby:
  `./build/clonk "Knights.c4f/Dunkelfels.c4s" "Knights.c4d" "Objects.c4d" --lobby`

* Join a server:
  `./build/clonk "Joki.c4p" --join=127.0.0.1`

  The spelling of the original (`/Lobby`, `/Join:127.0.0.1`) works as well. `./build/clonk --help` and
  `./build/clonk_server --help` list all options.

* Note on Port Forwarding:
  If hosting a game behind a router, you must forward TCP port 11111 to the host machine. Players who
  join do not need to forward anything.

  Network games work together with the original Clonk Planet 4.65: either side can host.

* Run a dedicated server:
  `./build/clonk_server "Easy.c4f/Goldmine.c4s" "Objects.c4d"`

  Players join it like any other game, also with the original Clonk Planet 4.65. The round stands still
  until the first player joins, ends when the last one leaves, and then starts again from the beginning.

  It uses the port above and the same `clonk.ini` as the game: `LocalName` is the name of the server,
  and with `MasterServerSignUp=1` it is in the list of the master server. For its own settings, start it
  with `CLONK_CONFIG=server.ini`.

  To build only the two servers (needs nothing but zlib): `cmake -B build -S . -DCLONK_BUILD_GAME=OFF`

* Run a master server (the list of open network games; the original one at www.clonk.de is gone):
  `./build/masterserver`

  It uses port 80, the only one the original game can connect to. On Linux this port needs extra
  rights: `sudo setcap cap_net_bind_service=+ep build/masterserver` (again after each build).
  For another port: `./build/masterserver 8080`, with `:8080` added to the address (not possible in
  the original game).

  Enter the address of the server in the network options of the launcher, or in `clonk.ini`:

  ```ini
  [Network]
  MasterServerAddress=my.server.example
  MasterServerSignUp=1
  ```

## Configuration

Settings are stored per user in `clonk.ini` (the original used the registry, `HKCU\Software\RedWolf Design\Clonk 4`):

* Linux: `~/.config/clonk-planet/clonk.ini` (or `$XDG_CONFIG_HOME/clonk-planet`)
* Windows: `%APPDATA%\Clonk Planet\clonk.ini`

On Linux the launcher adds itself to the application menu on its first start
(`~/.local/share/applications/clonk_launcher.desktop`), and again when the game folder has moved.
Delete the file to remove the entry; it does not come back.

`clonk.ini` is created on the first start from the defaults in `planet_data/clonk.ini`. The environment variable `CLONK_CONFIG` selects a different file. Each registry key is a section, e.g.:

```ini
[General]
Language=US

[Network]
LocalName=Clonk
```

## Registration codes
```
Clonk Planet 4.65 Freeware

To enable all features of the game, enter the following player name and code
in 'Options' / 'Registration'.

Player name: Freeware Player
Code: 3400356577

Name and code have to be entered exactly as displayed above.

Notice: use of a freeware code does not entitle you to any upgrades, support,
or use of additional web offers.

Developer password: Siedlerclonk
```
