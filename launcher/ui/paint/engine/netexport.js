// A finished paint job -> the file that goes to the other players (CDZ1, see online.md section 4). Runs in the launcher after every "Put it on my car".
// Colour 2048 per side of the car, finish and gloss mask 512, JPEG, everything a decoder does not need removed. Half a second to two seconds.
// Size: TARGET as long as quality .6 or better can hold it. Heavily worn designs on cars that use much of their sheet (Darkside, Sweet Tooth) cannot: then up to BIG rather than
// a worse picture or half the width. If everybody had such a design: 3 s more in the lobby, 16-19 s in a match. BIG = TARGET turns it off.
import * as G from './gl.js';
export const TARGET = 640e3, BIG = 900e3, LIMIT = 1 << 20, STEPS = [[2048, .8], [2048, .7], [2048, .6], [2048, .5, BIG], [2048, .4, BIG], [1024, .85, BIG], [1024, .7, BIG], [1024, .5, BIG], [1024, .3, BIG]];      // width, quality, size allowed
const cv = (w, h) => { const c = new OffscreenCanvas(w, h), g = c.getContext('2d', { willReadFrequently: true }); g.imageSmoothingQuality = 'high'; return [c, g]; };
const scaled = (c, w) => { while (c.width > w) { const h = c.width / 2, [x, g] = cv(h, c.height / 2); g.drawImage(c, 0, 0, h, c.height / 2); c = x; } return c; };
// APPn (JFIF, ICC, Exif, XMP) and comments go
export function strip(a) { const o = [a.subarray(0, 2)]; let p = 2; for (;;) { if (a[p] !== 0xFF) throw new Error('jpeg'); const m = a[p + 1], n = 2 + (a[p + 2] << 8 | a[p + 3]); if (m === 0xDA) { o.push(a.subarray(p)); break; } if (!(m >= 0xE0 && m <= 0xEF) && m !== 0xFE) o.push(a.subarray(p, p + n)); p += n; } const r = new Uint8Array(o.reduce((n, b) => n + b.length, 0)); let q = 0; for (const b of o) { r.set(b, q); q += b.length; } return r; }
const jpg = async (c, q) => strip(new Uint8Array(await (await c.convertToBlob({ type: 'image/jpeg', quality: q })).arrayBuffer()));
function read(B, t, w) { const gl = B.gl, d = G.tex(gl, w, w, gl.RGBA8), P = B.netCopy || (B.netCopy = G.program(gl, G.FULL, 'uniform sampler2DArray uT;in vec2 vUv;out vec4 o;void main(){o=texelFetch(uT,ivec3(gl_FragCoord.xy,0),0);}', 'netcopy')), f = G.fbo(gl, [d]); G.target(gl, f); for (const k of [gl.BLEND, gl.DEPTH_TEST, gl.CULL_FACE]) gl.disable(k); G.use(gl, P, { uT: t }); G.full(gl); const a = new Uint8Array(w * w * 4); gl.readPixels(0, 0, w, w, gl.RGBA, gl.UNSIGNED_BYTE, a); G.dropTex(gl, d); gl.deleteFramebuffer(f.f); return a; }
// roughness on the wire: 255 = leave this texel to the game; a gap below it, so that JPEG cannot mix the two up
export const wireRough = r => r >= 252 ? 255 : Math.min(Math.round(r * .9), 229);
// gloss for the game's own shaders: from the finish, on the car's own parts the factory's (BC7_FS in bake.js; eff = effect, factory gloss x share, share)
const glossOf = (r, m, c, fg, share) => { const b = share / 255, k = Math.max(1 - b, .004), R = Math.min((r / 255 - b) / k, 1), g = (1 - R) * (1 - R) * .85 + (.35 * c + .25 * m * (1 - R)) / 255 / k; return 255 * Math.min(1, Math.max(0, Math.min(1, Math.max(.02, g)) * (1 - b) + fg / 255 / Math.max(b, .004) * b)); };
export async function forNet(B, doc, vehicle, o = {}) {                 // B = Baker (bake.js)
  const e = B.e, res = 2048, F = 1024, small = o.finish || 512, sh = e.sheet(res, F, { one: true, mips: true }), col = new Uint8ClampedArray(res * res * 8), fin = [0, 1, 2, 3, 4].map(() => new Uint8ClampedArray(F * F * 8).fill(255));
  for (const s of [0, 1]) {
    // slice 0 whole (programs of the game that know no slices read it for both sides), in slice 1 only what this side shows: nobody sees the rest, and it costs a tenth of the file
    if (!s || o.both) { e.compose(doc, sh, { slices: [1 - s] }); e.compose(doc, sh, { slices: [s], clear: false }); } else e.compose(doc, sh, { slices: [s] });
    B.fill(sh); const c = read(B, sh.col, res), f = read(B, sh.fin, F), g = read(B, sh.eff, F); for (let i = 3; i < c.length; i += 4) c[i] = 255; col.set(c, s * c.length);
    for (let i = 0, k = s * f.length; i < f.length; i += 4, k += 4) { const v = [wireRough(f[i]), f[i + 1], f[i + 2], g[i], glossOf(f[i], f[i + 1], f[i + 2], g[i + 1], g[i + 2])]; for (let p = 0; p < 5; p++) fin[p][k] = fin[p][k + 1] = fin[p][k + 2] = v[p]; } }
  e.dropSheet(sh); const [C, x] = cv(res, 2 * res); x.putImageData(new ImageData(col, res, 2 * res), 0, 0); const planes = []; let rest = 24 + 72;
  for (let p = 0; p < 5; p++) { const d = fin[p]; let lo = 255, hi = 0, sum = 0; for (let i = 0; i < d.length; i += 4) { lo = Math.min(lo, d[i]); hi = Math.max(hi, d[i]); sum += d[i]; } if (hi - lo <= 4) { planes.push([p + 2, Math.round(sum * 4 / d.length), 0, new Uint8Array(0)]); continue; } const [c, g] = cv(F, 2 * F); g.putImageData(new ImageData(d, F, 2 * F), 0, 0); const b = await jpg(scaled(c, small), p === 4 ? .5 : .7); planes.push([p + 2, 0, Math.log2(small), b]); rest += b.length; }
  let used = null, b = null; for (const [w, q, most = o.target || TARGET] of o.steps || STEPS) { b = await jpg(scaled(C, w), q); used = [w, q]; if (rest + b.length <= most) break; } if (rest + b.length > LIMIT) throw new Error('too big');
  planes.unshift([1, 0, Math.log2(used[0]), b]); const h = new DataView(new ArrayBuffer(24 + 12 * planes.length)), look = o.look || lookOf(doc.look); h.setUint32(0, 0x43445A31); h.setUint16(4, vehicle, true); h.setUint8(6, 2); h.setUint8(7, planes.length); look.forEach((v, i) => h.setUint8(8 + i, v));
  planes.forEach(([what, value, log2, d], i) => { const p = 24 + 12 * i; h.setUint8(p, what); h.setUint8(p + 1, value); h.setUint8(p + 2, log2); h.setUint32(p + 4, d.length, true); }); const file = new Uint8Array(await new Blob([h.buffer, ...planes.map(p => p[3])]).arrayBuffer());
  const id = [...new Uint8Array(await crypto.subtle.digest('SHA-256', file)).subarray(0, 16)].map(v => v.toString(16).padStart(2, '0')).join(''); return { file, id, used, planes: planes.map(p => p[3].length || '=' + p[1]), fin };
}
// "look" of the document (engine2d.md 3: pearl, flakes, bump, dirt, glow) -> bytes 8-16 of the file
export function lookOf(l = {}) { const b = (v, d, k) => Math.max(0, Math.min(255, Math.round((v ?? d) * k))), p = l && l.pearl ? parseInt(l.pearl.slice(1), 16) : 0; l = l || {}; return [b(l.mirror, 1, 128), b(l.dirt, 0, 255), b(l.flakes, 700, .25), b(l.bump, 1, 128), p >> 16 & 255, p >> 8 & 255, p & 255, l.pearl ? 255 : 0, b(l.glow, .18, 255)]; }
