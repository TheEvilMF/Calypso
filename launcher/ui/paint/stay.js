// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// What is locked stays: "Twist it" and the Looks change everything else. A chip on the page "Twist it" switches it off.
const LAST = ['wear', 'original', 'dirt']; export const stay = { on: true };
export const locked = d => d.layers.flatMap(l => l.type === 'group' ? l.layers.filter(x => x.lock) : l.lock && !LAST.includes(l.type) ? [l] : []);
export const loose = d => { const go = L => L.flatMap(l => l.type === 'group' ? [{ ...l, layers: go(l.layers) }].filter(g => g.layers.length) : l.lock ? [] : [l]); return stay.on && locked(d).length ? { ...d, layers: go(d.layers) } : d; };      // without them: what a roll may take from
// the layers of a ready design with the locked ones of the player's on top of them
export const withLocked = (mine, L) => { const keep = stay.on ? locked(mine).filter(l => !L.some(x => x.id === l.id)) : []; if (!keep.length) return L; const i = L.findIndex(l => LAST.includes(l.type)), k = i < 0 ? L.length : i; return [...L.slice(0, k), ...keep, ...L.slice(k)]; };
