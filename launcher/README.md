# Calypso launcher

`Calypso.exe` is the launcher for Calypso, the PC port of Twisted Metal (2012). It is a small C#/.NET 10 program
that shows an HTML page in a WebView2 window (`ui\`), keeps the player's choices in `Calypso.json` and starts the
game the same way `play.bat` does.

## The rule about the game's own files

Calypso ships **nothing** from the game disc. Game art, music, movies, textures and any other file from the disc
(or from the official updates) must never be bundled, copied into `launcher\`, or committed. The launcher reads
them from the player's own files **at run time**:

| What | Read from |
|---|---|
| backdrop, logo, menu plates (`https://disc.calypso/art/<name>.png`) | `game\disc\PS3_GAME\USRDIR\ui\gfx\<name>.dds`, decoded in memory |
| the songs (`https://disc.calypso/music/<n>.mp3`) | `game\disc\PS3_GAME\USRDIR\audio\streams\music\*.xvag` |
| the game icon | `game\disc\PS3_GAME\ICON0.PNG` |
| the official updates (later) | `updates\extract\vXXXX` |

Only Calypso's own branding (`branding\`, e.g. the logo and the exe icon) is bundled.

## Building

It needs the .NET 10 SDK (built with 10.0.404). NuGet fetches the rest once (WebView2 1.0.4314.35,
the 10.0.15 runtime packs); after that it builds offline. Do not add other packages.

```bat
rem release build: launcher\bin\Release\net10.0-windows\Calypso.exe + the runtime's files + ui\
dotnet build launcher\Calypso.Launcher.csproj -c Release

rem what a player gets: launcher\publish\Calypso.exe (one file, the runtime inside it) + ui\
dotnet publish launcher\Calypso.Launcher.csproj -c Release
```

**Every build is self-contained** for 64-bit Windows (`RuntimeIdentifier` win-x64 and `SelfContained` in the
project file, the runtime pack from the local NuGet cache): `Calypso.exe` carries its own .NET runtime and starts on
a PC without .NET installed. (The first builds were framework-dependent and made Windows show an "install .NET"
dialog on a PC without the .NET 10 runtime, 2026-12-21.) `Calypso.lnk` in the project root starts
`launcher\publish\Calypso.exe`.

The launcher finds the project folder by walking up from its own folder until it finds `play.bat`, so it runs
from `bin\...` and `publish\` as well as from the project root. Set `CALYPSO_ROOT=<folder>` to point it somewhere
else (the tests use a scratch folder that way, so the real `Calypso.json` and `input.cfg` are never touched).

Command line (see `Program.cs`):

* `Calypso.exe` - the launcher window (a second start brings the open one to the front).
* `Calypso.exe --dry-run` - prints what Play would start (program, folder, every variable) and exits. Nothing
  is started. `--dry-run --env` prints only the variables, `KEY=VALUE` sorted by name. Exit code 1 = Play would
  fail (the reason is printed).
* `Calypso.exe --shot <folder>` - saves a picture of each page (`home.png`, `graphics.png`, `evilhd.png`,
  `controls.png`, 1600 x 1000) and exits. The window is drawn off the screen, takes no focus, has no taskbar button
  and is muted; Play is refused. `CALYPSO_SHOT_ROUTES=home,display,...` picks the pages, `CALYPSO_SHOT_DELAY=<ms>`
  the settle time (default 1500; the first page at least 3000), `CALYPSO_SHOT_VISIBLE=1` shows the window normally,
  `CALYPSO_SHOT_SIZE=1067x667` takes them at another size (this is the smallest the window can be).
  Test hook: `CALYPSO_SHOT_JS=<script>` runs in the page before the first picture; a string it leaves in
  `window.__shotResult` is written to `<folder>\shot-result.txt` at the end (used to check the music: fetch
  `https://disc.calypso/music/0.mp3` and walk its MP3 frames).
* `Calypso.exe --devtools` (or `CALYPSO_DEVTOOLS=1`) - with the browser's developer tools (F12).
* Paint Shop, tests only: `CALYPSO_DESIGNS=<folder>` instead of `designs\`, `TM_NEWCARS_DIR=<folder>` instead of
  `newcars\`; with `--shot`, `CALYPSO_SHOT_FILE=<file>` answers its file windows (none opens, the clipboard is left alone).
* Other variables: `CALYPSO_START=#graphics` (the page to open), `CALYPSO_NO_PLAY=1` (Play only does dry runs),
  `CALYPSO_TRACE=1` (every page message and disc request, and slow work on the window's thread, go to the log); for
  tests `CALYPSO_SCREEN=1366x728@96` (a made-up free part of the screen and its DPI) and `CALYPSO_FREE_MB=300` (made-up
  room on the drive).

The launcher's own log is `runs\launcher.log` (rotated past 2 MB).

## The page and the bridge

The page (`ui\index.html`, `app.css`, `app.js`) is served at `https://ui.calypso/` (a folder mapping onto `ui\`
next to the exe) and talks to the launcher through `chrome.webview.postMessage({id, cmd, args})`; the launcher
answers `{id, ok, result | error}` and sends the events `preparing {done, total}` (the pictures of the mods, before a
start), `gameStarted {pid}`, `gameExited {code, pid}`, `bakeStarted {waiting}`, `bakeProgress {phase, done, total}`,
`bakeFinished {code}`, `closeAsked {reason}`, `settingsChanged {settings}` and `inputChanged {input}` (somebody else wrote
`Calypso.json` or `input.cfg`: the game's own PC SETTINGS page) and `window {maximized}`.
Commands (`Bridge.cs`, which lists them all): `state` (version, root, disc, game {built, path, eboot, ebootPath},
settings, evilHd {packFound, textures, bytes, waiting, tool, esrgan}, gameRunning, gamePid, baking, bake,
settingsError, monitors [{name, primary}] in the game's PS3_MONITOR order, input), `status` (only the running /
baking part, cheap: the page asks every 4 s while something runs that Calypso did not start), `settings.get`,
`settings.set {key, value}`, `settings.reset {keys?}`, `songs.list`, `play {dryRun}`, `play.stop` (ends a start while the
mods are prepared), `mods.list`, `mods.set {id, on}`, `lists.list`, `lists.add {link}`, `lists.name {address, name}`,
`lists.remove {address}`, `input.set {key, value}` or `{values}`, `input.keys {keys?}`,
`input.reset`, `evilhd.bake`, `openFolder {which: saves|logs|playlogs|root|mods|evilhd}`, `log {text}`,
`window.minimize`, `window.maximize` (and back), `window.close {force?}`, `window.dragStart`, `window.resizeStart {edge}`.
The page shows an `error` to the player, so only a `BridgeException`'s text gets there; anything else goes to the log and
the page says that it did not work. The disc's art and music come from
`https://disc.calypso/` (`Services\AssetServer.cs`, answered off the window's thread, with HTTP ranges so the music
can seek); `https://disc.calypso/evilhd/before.png` and `after.png` are the Evil HD page's pair
(`Services\EvilHdPreview.cs`: a 128 x 128 part of one texture of the player's own pack, and the same part at half the
resolution; the pack keeps no originals, so "before" is the HD texture brought down to the original's size).
`https://disc.calypso/last_match/picture_1.bmp` is the picture of the last match: the game writes `last_match\match.json` and
the picture at the end of every match (`twistedmetal\src\tm_last_match.cpp`), `Services\LastMatch.cs` reads them, and the
card "Your last match" on the first page shows them (`ui\last_match.js`; `state` has them as `lastMatch`).

The page Music (`ui\options_music.js`, `Services\OwnMusic.cs`) is about the player's own music in the game: Spotify or another
player on his PC, steered by the game (`twistedmetal\src\tm_music.cpp`). He pastes the links of his playlists here once. Of a
link only `playlist|album|artist` and its 22 letters and digits are kept, in `music\lists.txt` (one line each: `playlist:<22>`,
a tab, its name; UTF-8, at most 48), everything else is refused. Name and picture (`music\playlist_<22>.jpg`, at the page as
`https://disc.calypso/lists/playlist_<22>`) come from `https://open.spotify.com/oembed`, Spotify's public page for links in other
pages: no key, no account, asked once when a link is added. Without an answer (no internet, a private list) the list is kept as
"Playlist 1", and the player names it. The game's own page MUSIC in PC SETTINGS shows these lists and has Spotify play one.
Or a folder on this PC: the row Folder opens Windows' own folder window, and choosing one turns the music on. The game reads and
plays the files itself (MP3, M4A, WMA, FLAC, WAV through Windows' own decoders).
On Linux the game cannot ask Windows what plays. There this launcher asks the desktop's players (MPRIS, `Linux\Players.cs`, over
`Linux\Bus.cs`) while a game runs and hands it over in `cache/music` (`twistedmetal\src\tm_music_files.h` describes the two
files); it also starts the lists and sets the volume. Tests: `tools/linux/test_music.py`.

A setting change that cannot be saved (`Calypso.json` not writable) is used until Calypso closes, and the page says
so; a damaged `Calypso.json` is reported when Calypso opens.

**A new page** has files of its own: its name goes into `ROUTES` in `app.js`, and `ui\<name>.js` and `ui\<name>.css` are
loaded by that. The script calls `addPage('<name>', { html, draw(), input(a), legend() })`; `ui\credits.js` is the example.
A link to it is any element with `data-act="go:<name>"`.

**Signs and words of keys**: the page shows the keys or the buttons of what was used last (keyboard and mouse, Xbox,
PlayStation, Switch; a pad's maker number decides before its name, `padKindOf`). `Defaults` (R, or Y / Triangle) is for
the open page only and asks first; everything goes back with the line `Reset all`. A row whose value is not under its own
key names its keys in `keys: [...]`, so that `Defaults` reaches them.

The page and the music: a random song on open, always one of the licensed songs (More Human Than Human, Dragula,
...); each round plays those first, in random order, then the game's own score.

The window has no frame of its own; the page draws the top bar. A press on an empty part of the bar sends
`window.dragStart` and the launcher moves the window as a title bar would (snap included); strips along its edges send
`window.resizeStart`. The page is 1600 x 1000 and zoomed to the window, which opens in the free part of its screen, can be
maximized, is never smaller than 1067 x 667 at 100 % and comes back where it was (`launcherWindow` in `Calypso.json`).
Minimized, the page is not drawn at all; while a game runs nothing on it moves, and pads are asked 30 times a second, only
when there is one. CSS `app-region` is
deliberately not used: with WebView2's non-client region support on, the launcher's window thread was busy 60-70 %
of the time recomputing the drag region (measured 2026-12-21), which also made every answer to the page late.

## Calypso.json

`Calypso.json` sits in the project root, next to `play.bat`. **The game's own PC SETTINGS page writes it too**, so it is read
again before every write and whenever it changes on the disc, and only the keys that changed here are written into it. The
last file that could be read is kept as `Calypso.json.good`; a damaged one is kept as `Calypso.json.bad`, the good copy (or
else the defaults) is used, and the page says so once. On the very first
start (no `Calypso.json`, and no `Calypso.json.bak` / `.bad` set aside by a reset or a damaged file) the choices of
the old launcher (`TwistedMetal.cfg`: window, scale, sync, aa, effects) are taken over once and written out, so a
later reset gives the defaults. With nothing to take over, `scale`, `aniso`, `ao` and `mblur` begin with the preset that
suits this PC (below), and a reset of them ends there.

```json
{
  "version": 1,
  "scale": 2,
  "fullscreen": true,
  "present": "default",
  "evilHd": false,
  "sharpen": 0,
  "hdr": "off",
  "aniso": 16,
  "ao": true,
  "mblur": true,
  "dblur": true,
  "glow": 100,
  "farDetail": false,
  "fov": 100,
  "monitor": 0,
  "musicVolume": 0.5,
  "musicMuted": false,
  "build": "rust",
  "fpsLimit": 0,
  "hdrPaper": 200,
  "hdrPeak": 0,
  "hdrDark": 0,
  "hdrMiddle": "auto",
  "hdrHighlights": 100,
  "hdrColor": 100,
  "hudSize": 100,
  "hudSides": 0,
  "hudTopBottom": 0,
  "perfDisplay": "off",
  "perfPlace": "top right",
  "perfKey": "F10",
  "borders": false
}
```

### The keys and what they do to the game

The `play.bat` column is the word that has the same effect (`play.bat hd sharp 3x` and so on).

| Key | Values (default) | play.bat | What the game gets |
|---|---|---|---|
| `scale` | 0.5..6 in quarters (2) | `1x` `2x` `3x` `4x` `6x` | `LD_SCALE=<n>`: the scene is drawn at n x 1280x704; a wide picture has more pixels across by itself (32:9: n x 2560x704). |
| `fullscreen` | true/false (true) | `window` = false | true: `PS3_FULLSCREEN=1` (borderless, covers the display). false: a window (`windowSize`). |
| `present` | `default` / `vsync` / `half` / `vrr` (default) | `vsync`, `half`, `vrr` | vsync: `LD_PRESENT_INTERVAL=1`. half: `LD_PRESENT_INTERVAL=2`, every second step of the screen. vrr: `LD_ALLOW_TEARING=1` (for G-Sync/FreeSync; the game caps at 4 under the refresh rate unless `fpsLimit` is set). default: neither. |
| `evilHd` | true/false (false) | `hd` | `LD_EVIL_HD=<root>\evilhd\pack`, `LD_TEX_DUMP=<root>\evilhd\new` (made if missing). After the game: the bake (below). |
| `shadows` | 1..4 (1) | - | above 1: `LD_SHADOW_SCALE=<n>`: the shadow map at n times the size. |
| `wide` | `auto` / `off` / `4:3` / `16:10` / `21:9` / `32:9` / a number 1.25..3.6 as text (auto) | - | `TM_WIDE=<value>`: auto: the view takes the window's own shape (21:9, 16:10). A shape or a number (width to height): that one, with bars where the window is another. Menus and loading screens stay 16:9 in the middle. off: 16:9 always. Split screen is always 16:9. |
| `dlss` | true/false (false) | - | `LD_DLSS=1`: NVIDIA DLSS makes the picture (page Evil HD; only on Windows and with a GeForce RTX card). While it runs, `upscaler`, `upscaleQuality` and `aa` rest; where it cannot, they count. An older file with `upscaler: dlss` counts as true. |
| `dlss5` | true/false (false) | - | `TM_DLSS5=1`, only with `dlss` and on Windows: the game loads `wrapper\ReShade64.dll` at its start (`Services\Wrapper.cs`, `twistedmetal\src\tm_wrapper.h`). Needs `nvngx_dlssnr.dll` in the folder `wrapper`, which the player brings. On switches `dlss` on too; `dlss` off switches it off. |
| `upscaler` | `off` / `fsr` / `xess` / `fsr1` (off) | (none) | fsr1: `LD_FSR=1`. The others: `LD_UPSCALER=<value>` and `LD_UPSCALE_QUALITY`. An older file with `fsr: true` counts as `fsr1`. |
| `upscaleQuality` | `native` / `quality` / `balanced` / `performance` (native) | - | `LD_UPSCALE_QUALITY=<value>`, only with an upscaler. |
| `aa` | `auto` / `off` / `fxaa` (auto) | - | `LD_FXAA=1` with fxaa; `LD_FXAA=2` with auto: the game smooths the edges when its picture is not much finer than the window. |
| `online` | true / false (true) | - | `PS3_NET_ONLINE=1`, `PS3_NET_LAN=<server>` (`none` while there is no server: the game's online pages say so): the title's LAN mode over the players' network (server\). |
| `playerName` | 3-15 of A-Z a-z 0-9 - _ (made up on the first start) | - | `PS3_NP_ONLINE_ID`: the name other players see. A reset keeps it. |
| `nameForever` | true/false (false) | - | the game writes it, with `playerName`, once the server has given him his name for good (twistedmetal/src/tm_name.cpp). From then on the page shows the name without a way to change it, and `settings.set` and a reset leave both alone. |
| `onlineServer` | host[:port] or empty (empty) | - | The server; empty = `Paths.OnlineServer`. |
| `designsOfOthers` | `all` / `none` (all) | - | none: `TM_DESIGNS_OF_OTHERS=none`: the other players in a match drive in factory paint. The player's own paint jobs lie in `designs\` (Services\PaintStore.cs says what is what there). |
| `reflex` | `off` / `on` / `boost` (off) | - | `LD_REFLEX=1` or `2`: NVIDIA Reflex; on other cards the frame cap waits at the start of a frame. |
| `sharpen` | 0..1 (0) | `sharp` (0.5) | above 0: `LD_SHARPEN=<x>`. 0: off (an `LD_SHARPEN` in the player's environment is removed). |
| `hdr` | `off` / `hdr10` / `scrgb` (off) | `hdr` = hdr10 | `LD_HDR=hdr10` or `LD_HDR=scrgb`. scrgb has no play.bat word. |
| `aniso` | 0..16 (16) | - | not 16: `LD_ANISO=<n>`: the least texture filtering along a surface; 0 = what the game asks for. |
| `ao` | true/false (true) | - | false: `LD_TM_AO=0` (ambient occlusion off). |
| `mblur` | true/false (true) | - | false: `LD_TM_MBLUR=0` (motion blur off). |
| `dblur` | true/false (true) | - | false: `LD_TM_SOFT=0` (the blur in the distance off). |
| `farDetail` | true/false (false) | - | true: `TM_DETAIL=1`: no rough far-away models; small things and effects are seen from further away. |
| `fov` | 80..130 in fives (100) | - | not 100: `TM_FOV=<percent>`: how much of the arena the camera shows in a match. |
| `glow` | 0..200 (100) | - | not 100: `LD_TM_GLOW=<percent>`. |
| `monitorName` | a screen's own id, or empty (empty) | - | `PS3_MONITOR=<id>`: the screen the game is on; empty = the main one, and so is one that is not connected. The ids are `calypso_pc.exe describe`'s. |
| `monitor` | 0..16 (0) | - | older files: `PS3_MONITOR=<n>` (the n-th display Windows lists) while `monitorName` is empty; the launcher turns it into the id as soon as it knows it. |
| `refresh` | 0..1000 Hz (0) | - | above 0: `PS3_REFRESH=<n>`: the screen's rate while the game covers it. Windows' own setting is never changed. |
| `refreshKept` | text (empty) | - | `PS3_REFRESH_KEPT`: the screen, size and rate the player said yes to; written by the game. For any other rate or screen the game asks first and goes back after ten seconds without an answer. |
| `windowSize` | `auto` / `<w>x<h>` (auto) | - | `PS3_WINDOW=<w>x<h>`: the window's size, also as the player pulled it. auto: 1280x720, on an ultrawide screen three quarters of the screen. |
| `musicVolume` | 0..1 (0.5) | - | launcher only (the menu music). |
| `musicMuted` | true/false (false) | - | launcher only. |
| `build` | `rust` / `ref` (rust) | `ref` | which program: `twistedmetal\build-rust\twistedmetal.exe`, or the C++ reference `twistedmetal\build\twistedmetal.exe`. A missing Rust build falls back to the reference one, as in play.bat. |
| `fpsLimit` | -1..1000 (0) | - | 10 or more: `LD_FPS_LIMIT=<n>`. -1: `LD_FPS_LIMIT=screen`, as many as the screen shows (4 fewer with vrr). 0 (or under 10): nothing set. |
| `hdrPaper` | 80..500 nits (200) | - | with HDR on and not 200: `LD_HDR_PAPER=<n>`: how bright white letters are. |
| `hdrPeak` | 200..2000 nits (0) | - | with HDR on: `LD_HDR_PEAK=<n>`. 0, and 600 (the default of older files): nothing set, the game takes what the screen says. A chosen 600 is kept as 601. |
| `hdrDark` | -5..5 (0) | - | with HDR on and not 0: `LD_HDR_DARK=<n>`: the darkest parts lifted or lowered. |
| `hdrMiddle` | `auto` / `-5`..`5` as text (auto) | - | with HDR on and not auto: `LD_HDR_MIDDLE=<n>`: the game between dark and white, in fifths of a doubling. auto: it follows `hdrPaper` by half. |
| `hdrHighlights` | 0..150 (100) | - | with HDR on and not 100: `LD_HDR_HIGHLIGHTS=<percent>`: how far fire and lamps rise above white. |
| `hdrColor` | 80..120 (100) | - | with HDR on and not 100: `LD_HDR_COLOR=<percent>`. |
| `hudSize` | 70..130 in fives (100) | - | `TM_HUD=<hudSize>,<hudSides>,<hudTopBottom>` when one of the three is not at its default: the size of the match's HUD in percent. |
| `hudSides` | -100..15 (0) | - | how many percent of the screen its left and right parts stand further in; below 0: further out (the game offers steps where its window has room for them), -100: to the edge. |
| `hudTopBottom` | -100..15 (0) | - | the same for its upper and lower parts. |
| `perfDisplay` | `off` / `fps` / `lows` / `full` (off) | - | not off: `TM_PERF=<value>`: frames a second, load and memory in a corner. |
| `perfPlace` | `top right` / `top left` / `bottom left` / `bottom right` (top right) | - | not top right: `TM_PERF_CORNER=<value>`. |
| `perfKey` | `F1`..`F10` / `off` (F10) | - | not F10: `TM_PERF_KEY=<value>`: the key that switches the display while the game runs. A key the player's map uses does what the map says. |
| `ownMusic` | true/false (false) | - | the game reads this and the next eight itself, from `Calypso.json`: the player's own music plays instead of the game's. `TM_OWN_MUSIC=0` keeps it off. |
| `ownMusicSource` | `player` / `folder` (player) | - | where it comes from: Spotify or another player on this PC, or a folder the game plays by itself. Not on Linux: there it is always the player. |
| `ownMusicFolder` | text (empty) | - | that folder, subfolders included. Empty: the Music folder of Windows. |
| `ownMusicShuffle` | true/false (true) | - | the folder's songs in any order, or by name. The song and the place in it are in `music\folder.txt`. |
| `ownMusicVolume` | 0..100 in fives (100) | - | how loud the music is while the game runs. For another player: in percent of the volume it has in Windows; it gets that back at the end (`music\volume.txt` remembers it if the game dies). |
| `ownMusicFilms` | `quieter` / `pause` / `same` (quieter) | - | what his music does while a film runs or a voice tells the story. |
| `ownMusicNames` | true/false (true) | - | a small plate with the name of each new song. |
| `ownMusicKeys` | `F6` / `F3` / `F1` / `off` (F6) | - | the first of three keys: the song before, pause, the next song. A key the player's map uses does what the map says. |
| `ownMusicPad` | `off` / `select` (off) | - | SELECT held and the d-pad: next song, the one before, pause. |
| `ownMusicOpen` | text (`:play`) | - | on no page: what follows `spotify:playlist:<22>` when the game has Spotify start a list. |
| `borders` | true/false (false) | - | true: `TM_BORDERS=1` (keeps the game's TV overscan border). |
| `balance` | console/official/shipped (console) | - | official, shipped: `TM_BALANCE=<value>`. console: not set: offline the disc's numbers, in the player's own online rooms the last official ones. In a room the host's choice counts for everybody (twistedmetal/src/tm_balance.cpp; docs/tus/TUS_PLAN.md). |
| `voiceChat`, `voiceVolume` | push / open / off (push); 0..200 (100) | - | No environment: the game reads them from Calypso.json itself (twistedmetal/src/tm_voice.cpp) and keeps `voiceMic`, the microphone's name in Windows, beside them (its own page PC SETTINGS, VOICE). |
| `language` | auto/en/fr/es (auto) | - | not auto: `PS3_LANG`: the game's texts and voices (all three are on the disc). auto: Windows' language, or a `PS3_LANG` the player has set himself |

Values are checked: numbers are brought into range, unknown choices and wrong types are refused
(`settings.set` returns false). The page may store keys of its own (letters, digits, `.`, `_`, `-`; at most 64
characters): they are kept in the file as given and do nothing to the game. The launcher keeps two there itself:
`launcherWindow` (above) and `evilHdOnce`: `wait` until the setup has made all of Evil HD (`evilhd\pack\recipe.txt`), then
`evilHd` goes on by itself and this is `done`. It is `done` too once the player has chosen, so his choice stays.

**The presets** (Low, Medium, High, Ultra: the cards of the Display page, the row Preset of the Graphics page) are no key: a
preset is the set whose `scale`, `aniso`, `ao` and `mblur` are in place, else it is Custom. The table and the rule for "best
for this PC" are in `twistedmetal\src\tm_presets.h`, once, for the game's own page and for the launcher, which asks
`calypso_pc.exe describe <id or size of the screen>` (`Paths.PcTool`, `Services\PcInfo.cs`): one JSON object with the card, the
sets and the best one. Without that program there are no cards, and everything else works.

The launcher-only game keys (`monitorName`, `refresh`, `windowSize`, `aniso`, `ao`, `mblur`, `dblur`, `glow`, `farDetail`, `fov`, `fpsLimit`, `hdrPaper`, `hdrPeak`, `hdrDark`, `hdrMiddle`, `hdrHighlights`, `hdrColor`, the three of the HUD, the three of the performance display, `borders`) each equal setting that
variable before running play.bat, which passes such variables on. Calypso owns them: the same variables in the
player's own environment are removed (below), so Calypso's "off" and defaults are what the game gets.

A full reset (`settings.reset` with no keys; the line `Reset all`) keeps the file it replaced as
`Calypso.json.bak`; `evilHd` is on after it when Evil HD is made.

### Set for every game (play.bat's fixed lines)

```
ROOT=<root>\                         (play.bat's own batch variables; the game inherits them)
EXE=<the program>
LD_SUBMIT_DRAWS=128
PS3_VFS_ROOT=<root>\game\disc
PS3_GAMEDATA_ROOT=<root>\saves       (made if missing)
RSX_LIVE_DRAW=1
RSX_SHADER_CACHE_DIR=<root>\cache\shaders   (made if missing)
TM_JQ_WORKERS=6
TM_JQ_EXTRA=10
TM_JQ_KEEP_BASE_FREE=0
SPU_MFC_LOOKUP_CACHE=1
GCM_SEMA_ACQUIRE=2
GCM_SEMA_ACQUIRE_OFFS=420
GCM_SEMA_ACQUIRE_GIVEUP=1
GCM_SEMA_ACQUIRE_MS=5000
TM_NO_MLAA=1
LD_TM_GPUFX=1                        (blur, glow and color on the graphics card, always; an older file's `postfx` is thrown away)
GCM_BLIT_WAIT_MS=0
GCM_PRESENT_EACH_FLIP=1
PS3_VERBOSE=0
PAD_CONFIG=<root>\input.cfg          (set even when the file is not there, as play.bat does)
TM_PC_TOOL=<calypso_pc.exe>          (`Paths.PcTool`: the guard of a refresh rate; the launcher runs `calypso_pc.exe back` at its start and after every game)
```

Removed from what the launcher passes on unless a choice sets them: the variables play.bat clears
(`LD_ALLOW_TEARING LD_PRESENT_INTERVAL PS3_FULLSCREEN LD_SCALE LD_EVIL_HD LD_TEX_DUMP LD_HDR LD_FXAA`)
and the ones Calypso's own settings decide (`LD_SHARPEN LD_FPS_LIMIT PS3_MONITOR LD_HDR_PAPER LD_HDR_PEAK LD_HDR_DARK LD_HDR_MIDDLE LD_HDR_HIGHLIGHTS LD_HDR_COLOR LD_ANISO LD_TM_AO LD_TM_MBLUR LD_TM_SOFT LD_TM_GLOW TM_BORDERS
PS3_REFRESH PS3_REFRESH_KEPT PS3_WINDOW TM_PC_TOOL TM_DETAIL TM_HUD TM_PERF TM_PERF_CORNER TM_PERF_KEY`;
play.bat passes these on from its console, Calypso does not), and the test switches the online server does not let in
(`GameLauncher.ClearedVars`, the same list as in twistedmetal/src/tm_files.cpp). Everything else in the launcher's own environment
passes on to the game, as with play.bat, so for example `set TM_HAVOK_PPU=0` (no Calypso
setting) before starting `Calypso.exe` works as it did before `play.bat`.

### How the game is started

* Program: `"<exe>" "<root>\twistedmetal\input\EBOOT.ELF"`, working folder `<root>\runs\play` (made if missing).
* Output to `runs\play\out.txt`, errors to `runs\play\err.txt` (new files each game, readable while it runs; not
  shared for writing, so a second start cannot empty them under a running game).
* No console window.
* Before a start: a small file is written into `saves`, `cache\shaders` and `runs\play` (one that cannot be written is named
  and nothing starts; under 500 MB of room is said and it starts), and the pictures of the mods that are on are made
  (`preparing` moves the bar on the page, `play.stop` ends it; there is no time limit).
* Play is refused (with the reason) when the game files are missing (`game\disc\PS3_GAME\USRDIR`), the game is
  not built, `EBOOT.ELF` is missing, a game is running, or an Evil HD bake is running. "Running" counts any
  `twistedmetal.exe` of this project folder (`build-rust` or `build`) and any `tools\evilhd\evilhd.exe`, whoever
  started it: play.bat, or a Calypso that was closed while one ran (`GameLauncher.FindRunning`, by the program's
  path; the old launcher `TwistedMetal.exe` in the root does not count). The page shows such a game as "Playing"
  and notices its end by asking `status` every 4 s. `--dry-run` reports it too (exit code 1).
* When the game ends, `GameLauncher.Exited` gives its exit code (play.bat ignores it). 0: nothing is said. 1: the game has
  told the reason itself, one line. Any other code is a crash: a box stays until it is answered (play again, close, open the
  logs), the code is in `launcher.log`, and the game's two logs are kept in `runs\play\crash` until the next crash.
* After every end (one it did not see too: at its next start) `KeyHelp` puts the shortcuts of Windows' Sticky, Filter and
  Toggle Keys back to what the registry says: the game switches them off while it is in front, and one that crashed cannot
  switch them on again.

### Evil HD on a player's PC

`Services\EvilHdMaker.cs` starts `engine\evilhd\setup_evilhd.py` half a minute after the setup is ready (and after every start of Calypso until
all is made): below every other program, in blocks of 40 textures. Play ends it at once, the game's end lets it go on. It stops for good only by
the player's word (`evilhd\make.txt`: `pause`, `no`; `yes` = also on a slow or small card). Room: 11 GB while it works (1.5 GB is always left
free), 8.4 GB in the end. No card with 4 GB of its own, more than three hours: it asks first. All made: `evilhd\pack\recipe.txt`, and `evilHdOnce` switches
it on. Its log: `logs\evilhd_setup.txt`. Off: `CALYPSO_NO_EVILHD=1`. Tests: `CALYPSO_FREE_MB`, `CALYPSO_CARD_MB`, `CALYPSO_BATTERY`; `tools\test_evilhd.py` attacks it
without a graphics card. "Do not make it" deletes what is made so far (`evilhd\away.txt` until that is done; what is not from here stays). One at a time in a
folder (`evilhd\make.lock`, end code 6). A notebook on battery waits for the cable. An update ends it like a game does. Originals that a power cut has spoiled are
seen by their check sum (byte 32 of the DDS head) and read again; an exchange of two packs that was cut off is finished at the next start.
A game that is played with Evil HD on before the pack is whole leaves its new textures to it; there is no bake after such a game.

### After the game: Evil HD

Exactly play.bat's last step: when Evil HD was on for that game and `evilhd\new` holds `*.dds` files, the launcher
runs

```
tools\evilhd\evilhd.exe bake "<root>\evilhd\new" "<root>\evilhd\pack" --esrgan "<root>\tools\realesrgan\realesrgan-ncnn-vulkan.exe" --clean 1
```

in `runs\play` with the game's environment, without a window. What it prints goes to `runs\play\evilhd.txt`
(play.bat showed it in its console). `GameLauncher.BakeStarted` (textures waiting), `BakeProgress` (about once a
second: Real-ESRGAN's pictures appearing in `evilhd\pack\_work\x4` out of the "N to make" evilhd.exe prints, then
the pack's new files) and `BakeFinished` (exit code, -1 = could not run; also when `evilhd.exe` is missing) tell
the page, which shows a progress bar on the Evil HD page. The bake is skipped when another `evilhd.exe` is already
working on the same folders; the textures then wait.

**Closing Calypso during a game with Evil HD on, or during the bake:** the page asks first (Quit, the window's X,
Alt+F4 and the taskbar's Close alike): Minimize, or Close anyway (a second Alt+F4 within 5 s also closes). Closed anyway during the game, that game's bake
does not happen (the game keeps running; its new textures wait in `evilhd\new`). The Evil HD page then shows them
as waiting with a **Make them now** button (`evilhd.bake`), and the next game with Evil HD bakes them too. A game
without Evil HD needs nothing from the launcher, so closing then is not asked about. A bake left running by a
closed Calypso finishes on its own; the next Calypso sees it (Play waits).

Differences from play.bat, and why:

* **Play waits for the bake.** The Evil HD mockup says "you can play meanwhile", but the bake writes the pack's
  files in place, and a game that loads a texture while its file is half written would read a broken one. play.bat
  could not start the next game during the bake either (its console was busy). `GameLauncher.IsBaking` tells the
  page to show "making textures" instead of Play.
* **`present` is one choice.** play.bat accepts `vsync vrr` together (both variables); the launcher offers one.
* **`scale` is always passed.** play.bat picks 2 (fullscreen) or 1 (window) unless `1x`..`4x` is given; the launcher's
  `scale` is what the player or the preset chose, in a window too.
* **`sharpen` above 0 is written out.** `play.bat sharp` keeps an `LD_SHARPEN` that was set before it; the launcher
  writes its own value (the same as `set LD_SHARPEN=<x>` then `play.bat sharp`).
* **`scrgb` HDR** has no play.bat word (`LD_HDR=scrgb`; the game supports it).

## input.cfg (the Controls page)

The Controls page reads and writes `input.cfg` next to `play.bat` (the game gets it as `PAD_CONFIG` and reads it once
when it starts, `ps3recomp\libs\input\cellPad.c`). `Services\InputConfig.cs` changes only these lines and keeps
everything else (notes) as it is:

* `deadzone_left`, `deadzone_right` (0..90 %, or the word `fine`: without the game's own deadzone; the page sends it as -1), `stick_curve` (0.2..5), `sensitivity_right` (10..400 %),
  `invert_right_y` (0/1), `trigger_threshold` (0..254), `vibration` (0..200 %), `trigger_effects` (0..200 %), `light_bar` (0/1), and the words `touch_pad` (`map`, `camera`, `off`) and `talk_button` (`back`, `ls`, `rs`, another button or `none`: held, it lets the others hear you): numbers are brought into the range
  the game accepts (outside it the game would quietly use its default).
* `pad.<A B X Y LB RB LT RT BACK START LS RS UP DOWN LEFT RIGHT>=<PS3 button or NONE>`: the Buttons box. Pick a PS3
  button (click it, or "Change a button" / right with the keyboard or controller) and press the controller button
  that should give it; the button that gave it before takes the pressed one's old PS3 button (a swap), so nothing
  is lost. These lines count while driving and flying; in the game's menus, questions and films every controller has its usual
  buttons (`cellPad.c`, `pad_own_now`), so an older `input.cfg` stays as it is and gets its menus back.
* `drive.<key>=`, `fly.<key>=`, `menu.<key>=`, `key.<key>=`: the keyboard and mouse. The page shows the map in use: the game's
  defaults (`keyDefaults`, the same list as in `cellPad.c`) until a key is changed, then the whole map is written. The page
  takes Windows' key, not the sign it writes. The default letters are places on the keyboard, as in the game: a French
  keyboard has Z Q S D for W A S D (`AtPlace`), and `Signs` gives the page what is printed on such keys.

A missing `input.cfg` is made from `input.cfg.example` on the first change (the example's commented line for a
setting, `# deadzone_left=0`, becomes the setting). `Defaults` puts the controller lines (or the keys, when their list is
open) back to the game's defaults (they become notes again) and keeps the file before as `input.cfg.bak`.

## Mods (the Mods page)

A mod is a folder in `mods\` (`mods\README.txt` says what goes into one); a `.zip` there is unpacked when the page looks.
`Mods.List()` gives them by name, so that a click does not move them, and `Mods.Problems` has one line for each file that is
no use as it is: a zip that cannot be read, one without a mod in it, a `.rar` or `.7z`. `Look again` always answers.

### Mods that bring their own program

A whole changed game (`Play <something>.cmd` or `.exe`), or a DLL for `engine\`. Nothing of one is ever changed, repaired or built by us:
it is laid down as its maker packed it and started the way he meant. Installed Calypso only (`engine\release.json`, no `play.bat`), Windows only.

* `Services\ModPack.cs` knows them by their layout; `ModRecipes.cs` is the short table of what the layout does not say (by the mod's number, for all its files).
* `Services\ModMade.cs` says for which Calypso a file is made, and asks the file: first the package (the number of a game code, the checksum of one of our programs, the
  version its scripts and programs name, its readme), then its name and page at GameBanana, then the day it was put up. A maker who brings a newer file needs nothing from us.
  Best for a maker: `Calypso 1.1.8` in the readme or in the name of the zip. Something that looks for exactly 1.1.8 gets exactly 1.1.8, also when 1.1.9 is here (what is the same in
  both is not loaded again); a DLL that names no version in its program gets the newest one with the same game code. **When the number is raised, the version that was public until then gets its line in the table there**
  (number of its game code, checksums, the hour it came out).
* INSTALL asks one question first (BACK is chosen): own program, who made it, GameBanana's scan, not checked by us. A scan that is not
  finished or not clean, or another checksum: no. Then `ModHouse.cs` builds `mods\_play\<number>\`: a small whole Calypso of the version the mod
  is made for (hard links, junctions; needs NTFS) with the package in it. Nothing of the mod is started for that.
* The big files of a house (cars, game code) are never the same file as ours: `mods\_play\_big\<checksum>` is the mods' own copy, shared by the houses.
  What a mod writes into its own ones stays its own; what another has changed is taken anew before PLAY.
* After an update the new launcher keeps what they need of the version before (here 1.1.7) while the old files still lie there (`ModHouse.Keep`, `mods\_play\_1.1.7`, with checksums in
  `sums.json`): its cars and its game code (126 MB) for everybody, all of it for who has such a mod. The rest is loaded from its release (`OldRelease.cs`:
  signed list, checksums). A version with the same game code and the same cars as the new one leaves only its `release.json`. Who never had 1.1.7: its own setup makes its game code from the player's disc copy, once (`mods\_play\_make`, step "code", 10 to 30
  minutes). Neither: "Too old", in the list, before the question. **So the releases from v1.1.7 on have to stay on GitHub, and this launcher has to be in the first
  version whose game code has another number than 70cea7f18fc13057.**
* YES counts for the one file he was asked about: another is the newest by then, he is asked anew. A copy put in by hand (`engine\winmm.dll`): he is asked, and
  it goes to `mods\_by_hand`, never away. `How` and `First` in `ModRecipes.cs`: where it is in the game, and the button to press first.
* PLAY (`ModProgram.cs`): one at a time. First `ModSafe.cs` copies our program, settings, key file, paint jobs and saves to
  `%LOCALAPPDATA%\Calypso\before_mod`. When none of its programs is left our files are compared and put back; the save is asked about.
  Files of the disc copy: the changed ones are struck from the setup's list, and the setup copies just these from the player's own disc ("Show your disc once more"). Evil HD and
  the other mods have no copy: it is said which are different. The copy of the key file goes at once. The launcher
  was closed meanwhile: at its next start, before it looks for missing parts. The house has no key file, online play is off in its settings
  and no server is in its surroundings. It is no cage: a program can do what the player can.
* `Calypso.exe --play-mod <number>`: what PLAY in the game's own page MODS leads to (`ModsHand.cs`).
* Tests, all with packages and a harmless program of our own (`tests\probe.c`): `tests\test_programs.py`, `tests\programs_pages.py` (pictures).

## Updates (a player's Calypso only)

`Paths.UpdateServer` is empty: nothing is asked, nothing is shown (`state.update` is null). With an address and `Paths.UpdateKey`:
`Services\Updater.cs` asks for `update-list.txt` at the start, on the page Online, before a start with online play on and after a game; loads what is
different into `calypso-update\files` (goes on where it was cut off). It lies in the newest release on GitHub, as flat names: the list and packs
(`update-<what>-<checksum>.zip`, one for each large file, one for each kind of small ones). GitHub leads on to another host: any https address is
followed, the signature and the checksums decide. A release that appears in the middle of a download: the new list is fetched and it begins anew; `Services\UpdateStep.cs`, a copy of Calypso.exe in `calypso-update\step`,
puts it in place when nobody uses the folder and brings the old files back when the new page does not draw itself within three minutes. After that the old
version stays in `calypso-update\old` until the new GAME has been at its title for 20 seconds once (it writes `calypso-update\title.txt`). A game that
ends with an error before that, twice without one, or a setup that fails: the page offers "Go back to X". `journal.json` holds where it stands:
placing, try, kept, back. A list older than one seen before, and an address that is not https, are refused. After a cut at any step the next
start finishes the way back first; when a file is held there, a window says so and nothing opens half old, half new. Tests: `CALYPSO_UPDATE_CUT` = a file or the n-th step.
`Services\UpdateList.cs` is the signed list and what an update may touch (`Ours`). `ui\update.js` is the notice. `tools\update_list.py` makes the key,
signs and checks; `tools\make_release.py --site` writes the packs; `tools\test_update.py` tries all of it on 127.0.0.x without a window.

`Calypso-Setup.exe` (`tools\setupexe`, `tools\make_setup.py`, `make_release.ps1 -Setup`) is the package in one file, with `Uninstall.exe` in it; `tools\test_setup.py`
tries it. Who gives a player's Calypso a new file or folder of the player's own names it in `Place` (tools\setupexe\Work.cs), or it stays when Calypso is removed.

## For the code (namespace `Calypso`)

* `Paths` - `Root`, `DiscRoot` (null when the disc is missing), `GameExe`, `SettingsFile`, `RunDir`, `PcTool`, plus
  `VfsRoot`, `RustExe`, `RefExe`, `GameExeFor(build)`, `Eboot`, `OutLog`, `ErrLog`, `BakeLog`, `SavesDir`,
  `ShaderCacheDir`, `InputConfig`, `InputConfigExample`, `EvilHdPack`, `EvilHdNew`, `EvilHdWork`, `EvilHdTool`, `EsrganExe`, `UpdatesDir`,
  `LegacySettingsFile`.
* `Settings` - `Load()`, `Load(path)`, `Save()`, `Get(key)`, `Set(key, JsonElement)`, `Set(key, object?)`,
  `Reset(keys?)`, `Reload()`, `KeepGood()`, `TakeNotice()`, `EvilHdOnce()`, `ToDictionary()`, typed properties (`Scale`, `Fullscreen`, `Present`, ...), `Defaults`,
  `CoreKeys`, `FirstStart`, `SuitThisPc(values)`, `AutoSave`, `LastError`, `SaveError`, event `Changed`.
* `PcInfo` - `Ask(monitor)` (calypso_pc.exe's answer), `BestSet(answer)`.
* `SafeFile` - `Write(path, bytes)`: whole or not at all. Every file of the player's is written with it.
* `GameLauncher` - `BuildEnv(settings)`, `Launch(settings, dryRun, stop)` -> `LaunchResult(Started, Pid, Error, Env, Notice, Folder)`,
  `Describe(settings)` (the `--dry-run` text), `ClearedVars`, `IsRunning`, `Pid`, `BakeFollows`, `IsBaking`,
  `FindRunning()`, `RunningGamePid()`, `BakeNow(settings)`, `BakeProgressNow()`, `EvilHdStatus()`, `Displays()`,
  events `Preparing`, `Started`, `Exited`, `BakeStarted`, `BakeProgress`, `BakeFinished`, `LogLine`. Every event except
  `Started` is raised on a background thread: marshal to the UI thread before touching the web view.
* `GameFiles` - `Look()`: are the game's files in a player's Calypso still its own (`engine\release.json`, and `changed.txt` from the game)? It only looks.
* `InputConfig` - `Read()`, `Set(changes)`, `SetKeys(map)`, `ResetController()` (input.cfg, above).
* `Mods` - `List()`, `Set(id, on)`, `Problems`, `Prepare(step, stop)`, `AddTo(env)`.
* `EvilHdPreview` - `TryServe(path, out png)` (the Evil HD page's before/after).
* `Dds` also reads BC7 mode 6 (the only mode the Evil HD pack's encoder writes).
