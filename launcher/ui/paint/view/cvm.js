// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The car file of the Paint Shop ("CVM1", made on the player's PC from his own game files by CarMesh.cs / export_cvm.py): reading, textures, ray picking.
// No third-party code.

const TYPES = { f32: Float32Array, s8: Int8Array, u8: Uint8Array, u32: Uint32Array };

export function parseCvm(buf) {
  const v = new DataView(buf);
  if (v.getUint32(0) !== 0x43564d31) throw new Error('not a car file');
  const jl = v.getUint32(4, true), base = 16 + jl, car = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 16, jl)));
  car.data = {};
  for (const k in car.arrays) { const a = car.arrays[k]; car.data[k] = new TYPES[a.type](buf, base + a.at, a.n * (k === 'index' ? car.indices : car.vertices)); }
  for (const t of car.tex) t.bytes = new Uint8Array(buf, base + t.at, t.size);
  return car;
}

// ---- DXT1 / DXT5 -> RGBA8, for the rare machine without the texture extension
export function decodeDxt(src, w, h, five) {
  const out = new Uint8Array(w * h * 4), bw = Math.max(1, w + 3 >> 2), bh = Math.max(1, h + 3 >> 2), c = new Uint8Array(16), al = new Uint8Array(8); let p = 0;
  for (let by = 0; by < bh; by++) for (let bx = 0; bx < bw; bx++) {
    let lo = 0, hi = 0;
    if (five) {
      const a0 = al[0] = src[p], a1 = al[1] = src[p + 1];
      if (a0 > a1) for (let i = 1; i < 7; i++) al[i + 1] = ((7 - i) * a0 + i * a1) / 7; else { for (let i = 1; i < 5; i++) al[i + 1] = ((5 - i) * a0 + i * a1) / 5; al[6] = 0; al[7] = 255; }
      lo = src[p + 2] | src[p + 3] << 8 | src[p + 4] << 16; hi = src[p + 5] | src[p + 6] << 8 | src[p + 7] << 16; p += 8;
    }
    const c0 = src[p] | src[p + 1] << 8, c1 = src[p + 2] | src[p + 3] << 8, ix = src[p + 4] | src[p + 5] << 8 | src[p + 6] << 16 | src[p + 7] << 24; p += 8;
    [c0, c1].forEach((q, i) => { c[i * 4] = (q >> 11) * 255 / 31; c[i * 4 + 1] = (q >> 5 & 63) * 255 / 63; c[i * 4 + 2] = (q & 31) * 255 / 31; c[i * 4 + 3] = 255; });
    const four = five || c0 > c1;
    for (let k = 0; k < 3; k++) { c[8 + k] = four ? (2 * c[k] + c[4 + k]) / 3 : (c[k] + c[4 + k]) / 2; c[12 + k] = four ? (c[k] + 2 * c[4 + k]) / 3 : 0; }
    c[11] = 255; c[15] = four ? 255 : 0;
    for (let i = 0; i < 16; i++) {
      const x = bx * 4 + (i & 3), y = by * 4 + (i >> 2); if (x >= w || y >= h) continue;
      const o = (y * w + x) * 4, k = (ix >>> 2 * i & 3) * 4; out[o] = c[k]; out[o + 1] = c[k + 1]; out[o + 2] = c[k + 2];
      out[o + 3] = five ? al[(i < 8 ? lo >> 3 * i : hi >> 3 * (i - 8)) & 7] : c[k + 3];
    }
  }
  return out;
}

export function uploadTexture(gl, t, aniso = 8) {
  const five = t.fmt === 'DXT5', x = gl.getExtension('WEBGL_compressed_texture_s3tc'), s = gl.getExtension('WEBGL_compressed_texture_s3tc_srgb'), o = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, o); let p = 0;
  for (let m = 0; m < t.mips; m++) {
    const w = Math.max(1, t.w >> m), h = Math.max(1, t.h >> m), n = Math.max(1, w + 3 >> 2) * Math.max(1, h + 3 >> 2) * (five ? 16 : 8), b = t.bytes.subarray(p, p + n); p += n;
    if (t.srgb ? s : x) gl.compressedTexImage2D(gl.TEXTURE_2D, m, t.srgb ? (five ? s.COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT : s.COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT) : (five ? x.COMPRESSED_RGBA_S3TC_DXT5_EXT : x.COMPRESSED_RGBA_S3TC_DXT1_EXT), w, h, 0, b);
    else gl.texImage2D(gl.TEXTURE_2D, m, t.srgb ? gl.SRGB8_ALPHA8 : gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, decodeDxt(b, w, h, five));
  }
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAX_LEVEL, t.mips - 1);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, t.mips > 1 ? gl.LINEAR_MIPMAP_LINEAR : gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  const a = gl.getExtension('EXT_texture_filter_anisotropic'); if (a) gl.texParameterf(gl.TEXTURE_2D, a.TEXTURE_MAX_ANISOTROPY_EXT, aniso);
  return o;
}

// ---- a finished design as the game loads it (<name>_colour.dds, <name>_finish.dds of the paint engine): BC7, two slices = the two sides, all smaller copies. For v.useSheet(colour, finish, { gain: 2 })
export function uploadDds(gl, buf, aniso = 8) {
  const v = new DataView(buf), u = i => v.getUint32(i * 4, true), h = u(3), w = u(4), mips = u(7), n = u(35); if (u(0) !== 0x20534444 || u(21) !== 0x30315844 || u(32) !== 98 && u(32) !== 99) throw new Error('not a design file');
  const x = gl.getExtension('EXT_texture_compression_bptc'); if (!x) throw new Error('this graphics unit cannot show finished designs (BC7)'); const t = gl.createTexture(), T = gl.TEXTURE_2D_ARRAY, f = x.COMPRESSED_RGBA_BPTC_UNORM_EXT, size = m => Math.max(1, (w >> m) + 3 >> 2) * Math.max(1, (h >> m) + 3 >> 2) * 16; let one = 0; for (let m = 0; m < mips; m++) one += size(m);
  if (buf.byteLength < 148 + one * n) throw new Error('the design file is cut off'); gl.bindTexture(T, t); gl.texStorage3D(T, mips, f, w, h, n);
  for (let s = 0; s < n; s++) { let p = 148 + s * one; for (let m = 0; m < mips; m++) { gl.compressedTexSubImage3D(T, m, 0, 0, s, Math.max(1, w >> m), Math.max(1, h >> m), 1, f, new Uint8Array(buf, p, size(m))); p += size(m); } }
  gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(T, gl.TEXTURE_MAG_FILTER, gl.LINEAR); const a = gl.getExtension('EXT_texture_filter_anisotropic'); if (a) gl.texParameterf(T, a.TEXTURE_MAX_ANISOTROPY_EXT, aniso); return t;
}

// ---- the picture that a level is reflected with (globals/rt/textures/reflectionmaps/<level>_r.rtt of the disc): head 128 bytes, 6 faces DXT5 with all their smaller copies, each face starts on 128. The usual cube, Z up
// -> { tex, sun: [direction, colour], sky: light on a flat place, ground: brightness of the ground }
export function uploadLevel(gl, buf) {
  const v = new DataView(buf), n = v.getUint16(8), mips = v.getUint8(14), size = i => Math.max(1, (n >> i) + 3 >> 2) ** 2 * 16; let face = 0; for (let i = 0; i < mips; i++) face += size(i); const step = face + 127 & ~127;
  if (n < 16 || n > 4096 || n & n - 1 || mips < 4 || mips > 13 || v.getUint16(10) !== n || buf.byteLength < 128 + 5 * step + face) throw new Error('not a level picture');
  // tex = the picture in linear light (floor, background); raw = the same bytes as plain numbers, as the game reads them: filtered first, turned into light afterwards (the car's reflections)
  const x = [gl.getExtension('WEBGL_compressed_texture_s3tc_srgb'), gl.getExtension('WEBGL_compressed_texture_s3tc')], T = gl.TEXTURE_CUBE_MAP, X = gl.TEXTURE_CUBE_MAP_POSITIVE_X, small = Math.max(0, Math.round(Math.log2(n / 32))), w = n >> small, px = [], end = [];
  const [tex, raw] = [0, 1].map(plain => {
    const t = gl.createTexture(), e = x[plain], f0 = e && (plain ? e.COMPRESSED_RGBA_S3TC_DXT5_EXT : e.COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT); gl.bindTexture(T, t);
    for (let f = 0; f < 6; f++) for (let i = 0, p = 128 + f * step; i < mips; p += size(i++)) {
      const b = new Uint8Array(buf, p, size(i)), k = Math.max(1, n >> i);
      if (e) gl.compressedTexImage2D(X + f, i, f0, k, k, 0, b); else gl.texImage2D(X + f, i, plain ? gl.RGBA8 : gl.SRGB8_ALPHA8, k, k, 0, gl.RGBA, gl.UNSIGNED_BYTE, decodeDxt(b, k, k, true));
      if (i === small && !plain) px.push(decodeDxt(b, k, k, true)); if (i === mips - 1 && !plain) end.push(decodeDxt(b, k, k, true));
    }
    gl.texParameteri(T, gl.TEXTURE_MAX_LEVEL, mips - 1); gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(T, gl.TEXTURE_MAG_FILTER, gl.LINEAR); return t;
  });
  // every pixel of a small copy: direction, colour, how much of the sphere it fills
  const DIR = [(a, b) => [1, -b, -a], (a, b) => [-1, -b, a], (a, b) => [a, 1, b], (a, b) => [a, -1, -b], (a, b) => [a, -b, 1], (a, b) => [-a, -b, -1]], lin = x => (x /= 255) <= .04045 ? x / 12.92 : ((x + .055) / 1.055) ** 2.4, L = [];
  for (let f = 0; f < 6; f++) for (let y = 0; y < w; y++) for (let x = 0; x < w; x++) { const a = (x + .5) / w * 2 - 1, b = (y + .5) / w * 2 - 1, d = DIR[f](a, b), r = Math.hypot(...d), o = (y * w + x) * 4, c = [0, 1, 2].map(k => lin(px[f][o + k])); L.push({ d: d.map(q => q / r), c, l: .2126 * c[0] + .7152 * c[1] + .0722 * c[2], a: 4 / (w * w * r ** 3) }); }
  const mean = (Q, g) => { let t = 0; const c = [0, 0, 0]; for (const q of Q) { const k = q.a * g(q); t += k; for (let i = 0; i < 3; i++) c[i] += q.c[i] * k; } return [c, t]; }, sky = mean(L, q => Math.max(0, q.d[2]))[0], [g, gt] = mean(L.filter(q => q.d[2] < -.75), () => 1);
  const up = L.filter(q => q.d[2] > .04), top = up.reduce((m, q) => Math.max(m, q.l), 0), peak = up.find(q => q.l === top), near = up.filter(q => q.d[0] * peak.d[0] + q.d[1] * peak.d[1] + q.d[2] * peak.d[2] > .96), d = [0, 1, 2].map(k => near.reduce((m, q) => m + q.d[k] * q.a * q.l ** 4, 0)), dl = Math.hypot(...d), [c, ct] = mean(near, q => q.l ** 2);
  // mirror: how much stronger the game mirrors this picture in a car that a player painted, so that chrome shines at night, too (ld_livery_mirror in the renderer: the same sum)
  const all = end.reduce((t, q) => t + .2126 * lin(q[0]) + .7152 * lin(q[1]) + .0722 * lin(q[2]), 0) / 6, mirror = Math.min(2, Math.max(1, .12 / Math.max(all, 1e-4)));
  return { tex, raw, n, mirror, sun: [d.map(q => q / dl), c.map(q => q / ct)], sky, ground: g.map(q => q / gt) };
}
// The light of a level as its makers wrote it down: levels/<level>.ltn of the player's disc, readable text, "numbers // name".
// -> { sun: direction TO the sun, sunColor, up, down (light from the sky, from the ground), grade: [r, g, b, saturation] } or null when the text is something else
export function parseLight(text) {
  const M = new Map(); for (const l of text.split('\n')) { const m = /^\s*(-?[\d.][-\d., e+]*?)\s*\/\/\s*(.+?)\s*$/.exec(l); if (m) { const v = m[1].split(',').map(Number); if (M.has(m[2])) M.get(m[2]).push(v); else M.set(m[2], [v]); } }
  const g = (k, n) => { const v = (M.get(k) || [])[0]; return v && v.length >= n && v.every(Number.isFinite) ? v.slice(0, n) : null; }, d = g('Sun Dir', 3), sunColor = g('Sun Color', 3), up = g('Ambient Color(up)', 3), down = g('Ambient Color(dn)', 3), l = d && Math.hypot(...d);
  if (!d || !(l > .1) || !sunColor || !up || !down) return null;
  const on = (g('Enable Color Grading', 1) || [0])[0], c = (M.get('Depth Range Color and Saturation') || []).slice(4, 8).map(v => v[0]);                                                                              // three rows for three distances; the game uses the middle one (596 logs of the port)
  return { sun: d.map(x => -x / l), sunColor, up, down, grade: on && c.length === 4 ? c : [1, 1, 1, 1] };
}

// ---- a tree of boxes over the triangles that are shown: screen point -> part, triangle, place in the paint sheet
export class Picker {
  constructor(car, shown) {                     // shown = list of part numbers
    const { pos, index } = car.data, L = []; for (const p of shown) { const e = car.parts[p]; for (let i = e.first; i < e.first + e.count; i += 3) L.push(i); }
    const n = L.length, C = new Float32Array(n * 3), B = new Float32Array(n * 6);
    this.car = car; this.how = car.parts.map(e => { const m = car.mats[e.mat]; return (e.kind === 'glass' ? 1 : 0) | (m.cut !== undefined ? 2 : 0); }); this.masks = new Map(); this.tri = Uint32Array.from(L);          // how: 1 = both sides are drawn, 2 = has holes
    L.forEach((i, t) => { for (let k = 0; k < 3; k++) { const a = pos[index[i] * 3 + k], b = pos[index[i + 1] * 3 + k], c = pos[index[i + 2] * 3 + k], lo = Math.min(a, b, c), hi = Math.max(a, b, c); B[t * 6 + k] = lo; B[t * 6 + 3 + k] = hi; C[t * 3 + k] = (lo + hi) / 2; } });
    const ord = Uint32Array.from(L.keys()), box = [], kid = [];
    const make = (a, b) => {                    // node = 6 numbers of the box; kid = [first, count] (leaf) or [-(second child), 0]
      const me = box.length / 6, lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], cl = [1e9, 1e9, 1e9], ch = [-1e9, -1e9, -1e9];
      for (let i = a; i < b; i++) for (let k = 0; k < 3; k++) { const o = ord[i]; lo[k] = Math.min(lo[k], B[o * 6 + k]); hi[k] = Math.max(hi[k], B[o * 6 + 3 + k]); cl[k] = Math.min(cl[k], C[o * 3 + k]); ch[k] = Math.max(ch[k], C[o * 3 + k]); }
      box.push(...lo, ...hi); kid.push(a, b - a);
      if (b - a > 6) {
        const d = ch.map((x, k) => x - cl[k]), ax = d[0] > d[1] ? (d[0] > d[2] ? 0 : 2) : (d[1] > d[2] ? 1 : 2);
        if (d[ax] > 1e-6) { ord.subarray(a, b).sort((x, y) => C[x * 3 + ax] - C[y * 3 + ax]); const m = a + b >> 1; make(a, m); kid[me * 2] = -make(m, b); kid[me * 2 + 1] = 0; }
      }
      return me;
    };
    if (n) make(0, n);
    this.ord = ord; this.box = Float32Array.from(box); this.kid = Int32Array.from(kid);
  }
  // o, d: ray in car space; only(part) -> may this part be hit
  ray(o, d, only) {
    const { box, kid, ord, tri, car } = this, { pos, index } = car.data, inv = d.map(x => 1 / (x || 1e-12)), st = [0]; let best = 1e9, hit = null;
    if (!box.length) return null;
    while (st.length) {
      const q = st.pop(), b = q * 6; let t0 = 0, t1 = best;
      for (let k = 0; k < 3; k++) { let a = (box[b + k] - o[k]) * inv[k], c = (box[b + 3 + k] - o[k]) * inv[k]; if (a > c) { const x = a; a = c; c = x; } if (a > t0) t0 = a; if (c < t1) t1 = c; }
      if (t0 > t1) continue;
      if (kid[q * 2 + 1] === 0) { st.push(-kid[q * 2], q + 1); continue; }
      for (let i = kid[q * 2], e = i + kid[q * 2 + 1]; i < e; i++) {
        const f = tri[ord[i]], A = index[f] * 3, P = index[f + 1] * 3, Q = index[f + 2] * 3;
        const e1x = pos[P] - pos[A], e1y = pos[P + 1] - pos[A + 1], e1z = pos[P + 2] - pos[A + 2], e2x = pos[Q] - pos[A], e2y = pos[Q + 1] - pos[A + 1], e2z = pos[Q + 2] - pos[A + 2];
        const px = d[1] * e2z - d[2] * e2y, py = d[2] * e2x - d[0] * e2z, pz = d[0] * e2y - d[1] * e2x, det = e1x * px + e1y * py + e1z * pz; if (Math.abs(det) < 1e-12) continue;
        const iv = 1 / det, tx = o[0] - pos[A], ty = o[1] - pos[A + 1], tz = o[2] - pos[A + 2], u = (tx * px + ty * py + tz * pz) * iv; if (u < 0 || u > 1) continue;
        const qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x, v = (d[0] * qx + d[1] * qy + d[2] * qz) * iv; if (v < 0 || u + v > 1) continue;
        const t = (e2x * qx + e2y * qy + e2z * qz) * iv; if (t <= 1e-4 || t >= best) continue;
        const part = this.partOf(f), how = this.how[part]; if (det < 0 && !(how & 1) || only && !only(car.parts[part], part) || how & 2 && this.hole(part, f, u, v)) continue;          // what the picture does not show cannot be hit: backs, holes of chain link and barbed wire
        best = t; hit = { part, first: f, u, v, dist: t, back: det < 0 };
      }
    }
    return hit && this.finish(hit, o, d);
  }
  hole(part, f, u, v) {
    const { uv, index } = this.car.data, m = this.car.mats[this.car.parts[part].mat].cut, [a, b, c] = [index[f], index[f + 1], index[f + 2]], at = k => (1 - u - v) * uv[a * 2 + k] + u * uv[b * 2 + k] + v * uv[c * 2 + k]; let q = this.masks.get(m);
    if (!q) { const t = this.car.tex[m]; this.masks.set(m, q = { w: t.w, h: t.h, px: decodeDxt(t.bytes, t.w, t.h, t.fmt === 'DXT5') }); } const x = at(0), y = at(1); return q.px[(Math.floor((y - Math.floor(y)) * q.h) % q.h * q.w + Math.floor((x - Math.floor(x)) * q.w) % q.w) * 4] < 107;
  }
  partOf(i) { const L = this.car.parts; let a = 0, b = L.length - 1; while (a < b) { const m = a + b + 1 >> 1; if (L[m].first <= i) a = m; else b = m - 1; } return a; }
  finish(h, o, d) {
    const { pos, nrm, uv, tan, index } = this.car.data, i = [0, 1, 2].map(k => index[h.first + k]), w = [1 - h.u - h.v, h.u, h.v], mix = (a, n, k) => w[0] * a[i[0] * n + k] + w[1] * a[i[1] * n + k] + w[2] * a[i[2] * n + k];
    const n = [0, 1, 2].map(k => mix(nrm, 4, k)), l = Math.hypot(...n) || 1, e = this.car.parts[h.part];
    return { ...h, vertices: i, weights: w, point: o.map((x, k) => x + d[k] * h.dist), normal: n.map(x => x / l), uv: [mix(uv, 2, 0), mix(uv, 2, 1)], side: tan[i[0] * 4 + 3] > 0 ? 0 : 1, kind: e.kind, paint: e.kind === 'paint' };
  }
}
