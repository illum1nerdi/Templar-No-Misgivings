# Store releases of the game

What Templar knows about each store's package, and what still needs checking against a real copy.

## Steam (released 2026-11-05)

Public facts (store page, SteamDB, the game's Steam discussions, 2026-12):

- App id **3066890** (Crusader: No Remorse), **3066900** (Crusader: No Regret). One Windows depot
  (3066891, build 25683642), about 2 GB on disk per the store page, the same figure GOG gives.
- Install folder `steamapps/common/Crusader No Remorse`. Steam starts
  `DOSBOX\Crusader No Remorse.exe` with `DOSBOX` as the working folder: a DOSBox package, like
  GOG's. Steam Deck: "Playable", run through Proton.
- EA sells it as a "faithful port". The higher-resolution movies "from the master tapes" that EA
  announced with the same batch of re-releases are for other titles (Road Rash, Wing Commander III,
  IV, Prophecy, Privateer 2); nothing public says Crusader's movies changed.
- Players report the same files as GOG's version 1.21, with the CD image named `GAME.BIN` instead
  of `GAME.GOG` (one report puts it in `DOSBOX/data`).

What Templar does with it:

- `templar --find-game` and `--prepare --game=auto` find the install through every Steam library
  in `steamapps/libraryfolders.vdf` and the app's `appmanifest_3066890.acf` (`installdir`).
  A first start with nothing imported imports it by itself (not under RecompLauncher or
  `--headless`).
- `--prepare` takes the game files from the folder; if it holds only a CD image (`GAME.BIN`,
  `GAME.GOG`, `.iso`, `.cue`) it reads the image, in 2048- or 2352-byte sectors.
- `tests/store/test_store_installs.py` checks both with a fake Steam library.

To check once a real copy is here:

1. The folder layout and the usecode file's checksum: if it is GOG's 1.21, ScummVM's detection
   table already knows it; if not, add the entry (the import prints the checksum it saw).
2. Whether `GAME.BIN` is raw (2352-byte) or plain (2048-byte) sectors, and whether there is a
   `.cue` beside it.
3. The movies in `FLICS/`: size, codec and length against GOG's. If they are new (higher
   resolution or another codec), the movie player needs a decoder for them; keep them 4:3 with
   square pixels, pillarboxed, and keep a setting for the original movies.
4. The executable's version string and any data file that differs from GOG's.
