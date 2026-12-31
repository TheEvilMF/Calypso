// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The page Music: the player's own music in the game, named as in the game's own PC SETTINGS: a folder with songs, which the game plays itself, or another player, and his Spotify playlists, whose
   links go in here once (Services\OwnMusic.cs). Loaded before app.js; what it uses of app.js is looked up when the page is drawn. */
'use strict';

const OwnMusic = {
  lists: null, naming: '', adding: false, folder: null,
  offered() { return !!(S.state && S.state.songsOfAFolder); },
  source() { return S.settings.ownMusicSource === 'folder' && this.offered() ? 'folder' : 'player'; },
  from(v) { if (v !== 'off') setSetting('ownMusicSource', v); setSetting('ownMusic', v !== 'off'); if (v === 'folder') this.look(); },
  async look() { try { this.folder = camelize(await Bridge.call('music.folder')); } catch (e) { this.folder = null; } this.show(); },
  async pick() {
    let r; try { r = await Bridge.call('music.pick'); } catch (e) { toast(e.message, true); return; }
    if (!r || !r.path) return;
    this.folder = { path: r.path, there: true }; setSetting('ownMusicFolder', r.path); this.from('folder');
    toast('The songs in this folder play in the game from now on.');
  },
  take(r) { r = camelize(r) || {}; this.lists = Array.isArray(r.lists) ? r.lists : []; return r; },
  show() { if (S.route === 'music') renderSettings(); },
  async load() { this.look(); try { this.take(await Bridge.call('lists.list')); } catch (e) { this.lists = this.lists || []; } this.show(); },
  async add(link) {
    if (this.adding) return;
    this.adding = true; this.show();
    try {
      const r = this.take(await Bridge.call('lists.add', { link })), first = !S.settings.ownMusic;
      if (first) setSetting('ownMusic', true);
      toast((r.named === false ? `It is there as ${r.added}: Spotify did not say its name, Change gives it one.` : `${r.added} is there.`) + (first ? ' Your own music is on from now on.' : ''));
    } catch (e) { toast(e.message, true); }
    this.adding = false; this.show();
  },
  async tell(cmd, args) { try { this.take(await Bridge.call(cmd, args)); } catch (e) { toast(e.message, true); } this.show(); },
  asked(l) {
    ask(l.name, 'Its name is only for you: in the game it stands under its picture.', [
      ['Back'], ['New name', () => { this.naming = l.address; renderSettings(); activateRow(rowsFor('music').find(r => r.key === 'name:' + l.address)); }], ['Remove', () => this.tell('lists.remove', { address: l.address })]]);
  },
  help(l) { return { t: l.name, img: l.picture ? DISC_BASE + 'lists/' + l.address.replace(':', '_') : '', cover: true, p: [`${l.kind} on Spotify.`, 'In the game: pause, PC SETTINGS, MUSIC, PLAYLISTS.'] }; },
  row(l) {
    if (this.naming === l.address) return { type: 'edit', key: 'name:' + l.address, label: 'New name', max: 80, ok: /[^\u0000-\u001f\u007f]/, only: 'A name is one line.', get: () => l.name, wrong: x => !x.trim() && 'A name needs a letter.',
      take: x => { this.naming = ''; if (x !== null) this.tell('lists.name', { address: l.address, name: x }); }, help: () => this.help(l) };
    return { type: 'act', label: l.name, note: () => l.kind, button: 'Change', run: () => this.asked(l), help: () => this.help(l) };
  },
};
const MusicPage = { title: 'Settings', rows: () => [
  { type: 'head', label: 'Your own music in the game' },
  { type: 'choice', key: 'ownMusic', keys: ['ownMusic'], optional: true, label: 'Your own music', get: () => S.settings.ownMusic ? OwnMusic.source() : 'off', set: v => OwnMusic.from(v),
    options: () => OwnMusic.offered() ? [['off', 'Off'], ['player', 'Spotify & others'], ['folder', 'Folder on this PC']] : [['off', 'Off'], ['player', 'On']],
    help: () => OwnMusic.source() === 'folder' ? { t: 'Your own music', p: ['The game plays the songs in a folder on this PC in place of its own music. Only you hear it.', 'Pause them, and the game\u2019s music is back. Engines, guns and voices stay.'] } : ({ t: 'Your own music', p: ['Spotify or any other player on this PC in place of the game\u2019s music. Only you hear it.', 'Let your player play, the game\u2019s music goes silent. Pause it, and the game\u2019s is back. Engines, guns and voices stay.'], note: 'It works with Spotify Free too. Nobody has to log in here.' }) },
  ...(OwnMusic.source() !== 'folder' ? [] : [
    { type: 'act', key: 'ownMusicFolder', keys: [], label: 'Folder', note: () => { const p = (OwnMusic.folder || {}).path || ''; return p.replace(/\\+$/, '').split('\\').pop() || (p ? p : 'None yet'); }, button: 'Choose', run: () => OwnMusic.pick(),
      help: () => ({ t: 'Folder', p: [((OwnMusic.folder || {}).path || 'Choose the folder with your songs.').replace(/\\/g, '\\\u200b'), 'MP3, M4A, WMA, FLAC and WAV files work, in its subfolders too.'], note: OwnMusic.folder && !OwnMusic.folder.there ? 'This folder is not there right now.' : '' }) },
    { type: 'choice', key: 'ownMusicShuffle', optional: true, label: 'Shuffle', options: onOff, dim: () => !S.settings.ownMusic,
      help: () => ({ t: 'Shuffle', p: ['The songs come in a mixed order. Off: in the order of their names, folder by folder.'] }) }]),
  { type: 'range', key: 'ownMusicVolume', optional: true, label: 'Volume', min: 0, max: 100, step: 5, fmt: v => v + '%', dim: () => !S.settings.ownMusic,
    help: () => OwnMusic.source() === 'folder' ? { t: 'Volume', p: ['How loud your songs are beside the game.'] } : ({ t: 'Volume', p: ['How loud your player is beside the game. 100% is the volume you gave it yourself.', 'It gets that back when the game ends.'] }) },
  { type: 'choice', key: 'ownMusicFilms', optional: true, label: 'During films', options: [['quieter', 'Quieter'], ['pause', 'Paused'], ['same', 'As loud']], dim: () => !S.settings.ownMusic,
    help: () => ({ t: 'During films', p: ['What your music does while the story is told, so that you can follow it.'] }) },
  { type: 'choice', key: 'ownMusicNames', optional: true, label: 'Song names', options: onOff, dim: () => !S.settings.ownMusic,
    help: () => ({ t: 'Song names', p: ['The name of each new song at the top right, for a few seconds.'] }) },
  { type: 'choice', key: 'ownMusicKeys', optional: true, label: 'Music keys', options: [['F6', 'F6 F7 F8'], ['F3', 'F3 F4 F5'], ['F1', 'F1 F2 F3'], ['off', 'Off']], dim: () => !S.settings.ownMusic,
    help: () => ({ t: 'Music keys', p: ['Three keys that work at any time in the game: the song before, pause, the next song.'] }) },
  { type: 'choice', key: 'ownMusicPad', optional: true, label: 'On the controller', options: [['off', 'Off'], ['select', 'Select + D-pad']], dim: () => !S.settings.ownMusic,
    help: () => ({ t: 'On the controller', p: ['Hold Select: right is the next song, left the one before, down is pause. Select alone does what it always did.'] }) },
  ...(OwnMusic.source() === 'folder' ? [] : [{ type: 'head', label: 'Your Spotify playlists' },
  { type: 'edit', key: 'ownMusicAdd', label: 'Add a playlist', max: 400, ok: /[A-Za-z0-9:\/.?=&_%~+-]/, only: 'Paste the link of a playlist.', get: () => '', empty: () => OwnMusic.adding ? 'Looking it up\u2026' : 'Paste its link', take: x => { if (x) OwnMusic.add(x); },
    help: () => ({ t: 'Add a playlist', p: ['In Spotify: the three dots of a playlist, Share, Copy link.', `Then ${sign('a')} here, Ctrl+V, and ${sign('a')} again.`, 'Albums and artists work too.'], note: 'In the game you pick one, and Spotify plays it behind the game.' }) },
  ...(OwnMusic.lists || []).map(l => OwnMusic.row(l))]),
] };
