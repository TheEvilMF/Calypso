# Calypso on Linux and the Steam Deck

Calypso for Linux is the same game with the same parts as on Windows, in one file: an AppImage.

We have tried it on Linux from the setup into a match, but only on a computer without a real graphics card, without a screen and without speakers. So we do not know yet how fast it runs on your PC or on a Steam Deck, and something may go wrong. Please tell us both: when it works, and when it does not.

Calypso only writes into two folders of its own (the last part says which). It never asks for a password.

## What you need

- Your own disc of Twisted Metal for the PS3, the American one (BCUS-98106), as a disc image (`.iso`) or a folder.
- About 40 GB of free space while the game is set up. 18 GB stay taken. Evil HD, the sharper textures, needs 11 GB more while it is made and keeps 9 GB.
- A PC with an Intel Core from 2013 on or any AMD Ryzen, 16 GB of memory, and a graphics card that knows Vulkan 1.3. Or a Steam Deck.
- NVIDIA: driver 595 or newer. AMD and Intel: a system with all its updates.
- Internet during the setup.

## Install it

1. **Steam Deck only:** switch to Desktop Mode. Press the STEAM button, then Power, then Switch to Desktop.
2. Download [Calypso-x86_64.AppImage](https://github.com/TheEvilMF/Calypso/releases/latest/download/Calypso-x86_64.AppImage), about 1 GB.
3. Click the file with the right mouse button (Steam Deck: L2). Choose **Properties**, then **Permissions**, and allow it to run. The line is called something like *Is executable* or *Allow executing file as program*.
4. Double-click the file. The first start takes about a minute, and for a while you may see nothing. Then the window of Calypso opens.
5. Press **PLAY**. It asks *Where is your disc?* Press **DISC IMAGE** or **FOLDER** and pick yours. Having a look at it can take a minute.
6. Press **SET UP THE GAME**. On a fast PC this takes 10 to 40 minutes. How long a Steam Deck needs, nobody knows yet: plug it in. You may close Calypso, it carries on the next time.
7. It says *Ready to play*. Press **PLAY**. The first start of the game takes a few minutes longer than the others.

Keep the AppImage. It is what you start every time.

## Steam Deck: play in Gaming Mode

You need Desktop Mode to download the file, allow it to run and add it to Steam. After that the setup and the game start from Gaming Mode, too.

1. Open Steam in Desktop Mode. Choose **Games**, then **Add a Non-Steam Game**, then **Browse**, and pick the AppImage.
2. Do not switch on a compatibility tool for it. Calypso brings its own.
3. Go back to Gaming Mode and start it from your library. If the game does not start, Calypso says why.

## Updates

Calypso tells you on its first page when there is a new version, and **UPDATE NOW** does the rest. Now and then it may ask you to download a new AppImage. Then put the new file in the place of the old one. Your game, saves and settings stay.

## What we would like to know

One line for each is enough. The top of the list matters most.

1. Which graphics card or which Steam Deck (LCD or OLED), and which Linux.
2. Does the setup reach *Ready to play*, and how long did it take?
3. Is the picture right? Is anything black, white, flickering or missing?
4. How fast is it? Press <kbd>F10</kbd> in the match: numbers appear in a corner, every press shows more or fewer of them. On a Steam Deck switch them on before you play: SETTINGS, HUD, Performance display.
5. Do you hear music, engines and voices? Does the sound crackle?
6. Does your controller work, and does it vibrate?
7. Does the film at the start of the story have a picture?
8. Does the game come back after you switched to another program, or after the Deck was asleep?

Tell us in [an issue](https://github.com/TheEvilMF/Calypso/issues) or on our Discord.

NVIDIA's low latency and your own music from a folder do not work on Linux yet. Music from a player on your desktop should, but we could not try it with Spotify.

## It does not work

Do these in this order, and stop as soon as it works.

**Start it once more.** If the first start was cut off, the next one repairs that by itself. Give it a minute.

**Let it look at your PC.** Open the program called *Terminal* or *Konsole*. Copy this line, paste it there with the right mouse button and press Enter:

```
~/Downloads/Calypso-x86_64.AppImage --check > ~/Downloads/calypso-check.txt 2>&1
```

After a few seconds there is a new file `calypso-check.txt` in your Downloads. A line that begins with `NO` is a reason why it cannot work.

**Does that file talk about FUSE or mount?** Then start Calypso with this line. It needs 2 GB of free memory for it and starts more slowly:

```
~/Downloads/Calypso-x86_64.AppImage --appimage-extract-and-run
```

**Let it repair itself.** Close Calypso first. Your game, saves and settings stay.

```
~/Downloads/Calypso-x86_64.AppImage --repair
```

**Still nothing?** [Open an issue](https://github.com/TheEvilMF/Calypso/issues) and say what you did just before. If the setup stops, press **COPY REPORT** and paste that: your name is not in it.

These files help us, too. **The name of your user account can be in them**, so look into them first, and take it out if you do not want it in public:

- `calypso-check.txt` from your Downloads
- the folder `logs` in `~/.local/share/calypso`. To get there, open your file manager, press <kbd>Ctrl</kbd> and <kbd>L</kbd> together, paste `~/.local/share/calypso` and press Enter. The files of the game are written anew at every start, so take them before you start it again.

## Other things worth knowing

- **Calypso in your menu of programs:** `~/Downloads/Calypso-x86_64.AppImage --menu`. Out of it again: `--no-menu`.
- **DualSense and DualShock 4:** the triggers that push back, the light and the touch pad need leave from your system. With Steam installed you have it. Without Steam, the file `engine/linux/70-calypso-controllers.rules` in Calypso's folder says what to do.
- **What is in the file:** Wine and other programs of others that run the game. Their licences are on the page CREDITS. Their source code is `Calypso-Linux-sources.tar`, beside the download. You do not need it to play.

## Remove it

Close Calypso. Delete the AppImage and the folder `~/.local/share/calypso`. **Your saves are in that folder, too.** If there is a small folder `~/.cache/calypso`, delete it as well. Nothing else was changed.
