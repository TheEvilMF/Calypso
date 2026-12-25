CALYPSO MODS

To play one
  Put the mod's folder, or its .zip, in this folder.
  Open Calypso, go to Mods, turn it on.
  Two mods that change the same thing: the one turned
  on last wins. Your game files are never changed:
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
      Crazy 8, Yellow Jacket, Twister and Dragula are in
      it, too:
      CRAZY8_INITIAL_HEALTH, crazy8 - SpecialRegenTime ..

Online
  Mods are for playing offline. While one is on, online
  play is off: everybody in a match plays the same game.
  Turn your mods off to play online. Evil HD is part of
  Calypso and works online.

Please share only your own work, not the game's files.
