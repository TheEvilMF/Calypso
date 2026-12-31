CALYPSO MODS

To play one
  In the game's main menu, or in Calypso, choose Mods.
  There are the mods from GameBanana. Choose one and
  press Install. That is all: it is loaded, checked and
  turned on. The game starts anew with it.

  A mod from somewhere else: put its folder, or its
  .zip, in this folder. Then turn it on under Mods.

  Two mods that change the same thing: the first one in
  the list wins. Your game files are never changed:
  turn a mod off and the game is as it was.

To make one
  A mod is a folder in here. All of it is optional:

  mod.json
      { "name": "My mod", "author": "Me",
        "version": "1.0",
        "description": "What it does." }

  preview.jpg (or preview.png)
      The picture on the Mods page.

  textures\
      Pictures in place of the game's, named by the
      game's own texture: <16 letters>_<w>x<h>.png or
      .dds. The folder evilhd\pack (Evil HD) holds those
      made on your PC so far under those names: find the
      one you want, change it, save it here with the same
      name. Any size works. PNG, or DDS as BC7, DXT1, DXT5 or
      32-bit, best with mipmaps.

  files\
      The game's own files, with the same path as in
      game\disc\PS3_GAME\USRDIR. For example
      files\cars\axel\axl_prot.rtt
      Whole .psarc archives work the same way.

  balance.csv
      The game's numbers: damage, health, speed,
      reload times. One a line: NAME,VALUE
      The file balance_names.csv appears here after the
      first match and lists all of them with the value
      the game has.
      Crazy 8, Yellow Jacket, Twister, Dragula and Mr. Slam are in
      it, too:
      CRAZY8_INITIAL_HEALTH, crazy8 - SpecialRegenTime ..

To put one on GameBanana
  Pack the mod's folder as a .zip, made as above.
  Several versions of one mod: a folder for each, or a
  .zip for each. Players are asked which one.
  A mod with a program of its own (.exe, .dll, .cmd) is
  another thing. Players are asked once if they trust you,
  then it is installed as you packed it, in a place of its
  own beside a whole Calypso, and they start it with Play.
  Calypso has to see how it starts:
      a file named Play ... (.cmd, .bat or .exe), at the top
      or in the one folder of the .zip, or
      engine\winmm.dll (or version.dll, dxgi.dll), which the
      game loads by itself, with mods\<your mod> beside it.
  If it needs one version of Calypso, put the number in the
  name of the .zip: my_mod_1.1.7.zip
  A .zip with a program that lies in this folder is not
  opened: those come from GameBanana, where it is checked
  for viruses.

The folders here that begin with _
  _play     the mods with a program of their own. Each has
            its own small Calypso in here, and its own save.
            Take one away under Mods, with Remove.
     _1.1.7 what they need of Calypso 1.1.7. Keep it: a
            newer Calypso has to build it again, half an
            hour.
     _big   files that several of them share.
     _make  left over when that building was broken off.
  _by_hand  what you had put into Calypso by hand and let
            the launcher take away. Yours: delete it when
            you do not want it any more.
  _hand     how the game and the launcher talk.

Online
  Mods are for playing offline. While one is on, online
  play is off: everybody in a match plays the same game.
  Turn your mods off to play online. Evil HD is part of
  Calypso and works online.

Please share only your own work, not the game's files.
