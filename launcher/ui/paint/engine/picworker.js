// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// everything slow about a player's picture, away from the page: read, turn upright, make smaller, write anew, background away
import { importPicture, pictureAway, asPicture } from './doc.js';
const OPS = { bring: a => importPicture(a.blob, a.name), bitmap: a => { const c = new OffscreenCanvas(a.bmp.width, a.bmp.height); c.getContext('2d').drawImage(a.bmp, 0, 0); a.bmp.close(); return asPicture(c, a.name); }, away: a => pictureAway(a.p, a.o) };
onmessage = async m => { const { no, op, a } = m.data; try { const r = await OPS[op](a), p = r.picture || r; postMessage({ no, r }, p.bytes ? [p.bytes.buffer] : []); } catch (e) { postMessage({ no, error: String(e && e.message || e) }); } };
