// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* "Your last match", the card at the lower right of the first page: S.state.lastMatch, which the game wrote (Services\LastMatch.cs).
   The maps and cars are named as the title names them, in its language. Loaded before app.js; esc, S and DISC_BASE are its. */
'use strict';

const LastMatch = {
  MODE: { challenge: 'Challenge', story: 'Story', split: 'Split screen', online: 'Online' },
  RESULT: { won: 'Won', lost: 'Lost', tie: 'Tie' },
  place(n) { return n + (n % 100 > 10 && n % 100 < 14 ? 'th' : ['th', 'st', 'nd', 'rd'][n % 10] || 'th'); },
  time(s) { const ms = Math.round(s * 1000), two = n => String(n).padStart(2, '0'); return `${two(Math.floor(ms / 60000))}:${two(Math.floor(ms / 1000) % 60)}.${String(ms % 1000).padStart(3, '0')}`; },      // as the title writes it
  /* the second line: kills, place or how it ended, car */
  line(m) {
    const parts = [], left = m.result === 'left', kills = m.kills === 1 ? '1 kill' : `${m.kills > 0 ? m.kills : 'No'} kills`;
    if (left) parts.push('Left early');
    if (m.mode === 'story') { if (!left) parts.push(this.RESULT[m.result]); if (m.finish > 0) parts.push(this.time(m.finish)); }
    else if (m.endurance) parts.push(m.kills === 1 ? '1 opponent killed' : `${m.kills > 0 ? m.kills : 'No'} opponents killed`);
    else {
      if (m.kills >= 0) parts.push(kills);
      const first = m.place === 1, fits = m.place && m.of > 1 && (m.result === 'won' ? first : m.result === 'lost' ? !first : true);      // LAST MAN STANDING: the best of the table can have lost
      if (left) ;
      else if (m.teams && this.RESULT[m.result]) parts.push(m.result === 'tie' ? 'Tie' : 'Your team ' + m.result);
      else if (m.result === 'tie') parts.push('Tie');
      else if (fits) parts.push(`${this.place(m.place)} of ${m.of}`);
      else if (/^player [1-4]$/.test(m.winner || '')) parts.push('P' + m.winner.slice(1) + ' won');
      else parts.push(this.RESULT[m.result]);
    }
    parts.push(m.car);
    return parts.filter(Boolean).join(' \u00b7 ');
  },
  /* resting the pointer on the card: when it was, how long, and a story event's own name */
  tip(m) {
    const t = [m.event || ''], min = Math.round(m.seconds / 60);
    if (m.ended > 0) t.push(new Date(m.ended * 1000).toLocaleString('en-GB', { weekday: 'long', day: 'numeric', month: 'long', hour: '2-digit', minute: '2-digit' }));
    if (m.seconds > 0) t.push(min > 1 ? `${min} minutes` : min ? '1 minute' : `${Math.round(m.seconds)} seconds`);
    return t.filter(Boolean).join('\n');
  },
  /* false: nothing to say about matches before the game is set up */
  render(ready) {
    const card = $('#gameCard'), pic = $('#cardPic'), m = S.state && S.state.lastMatch;
    if (!m && !ready) { card.title = ''; pic.classList.remove('match'); return false; }
    card.querySelector('h4').textContent = 'Your last match';
    $('#cardTitle').textContent = m ? [this.MODE[m.mode], m.map || m.event].filter(Boolean).join(' \u00b7 ') : 'None yet';
    $('#cardMeta').textContent = m ? this.line(m) : 'Play one, and it is shown here.';
    card.title = m ? this.tip(m) : '';
    const url = m && m.picture ? `${DISC_BASE}last_match/${m.picture}?${m.ended}` : '';
    if (url !== this.url) { this.url = url; pic.style.setProperty('--match', url ? `url("${url}")` : 'none'); }
    pic.classList.toggle('match', !!url);
    return true;
  },
};
