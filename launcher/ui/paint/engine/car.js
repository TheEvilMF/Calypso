// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The car as the paint engine needs it: triangles sorted by side sheet ("slice"), seam fins, islands, sharp edges, BVH.
// Input (made on the player's PC from the player's own files): pos, nrm, uv (float32), idx (uint32), parts [{first,count,paint,...}]
import { V } from './gl.js';

// the real car file (.cvm, view3d.md section 3; made on the player's PC by the launcher from the player's own disc)
export async function loadCvm(url, name, o = {}) {
  const r = await fetch(url + name + '.cvm'); if (!r.ok) throw new Error(name + '.cvm ' + r.status); return fromCvm(await r.arrayBuffer(), o); }
export function fromCvm(B, o = {}) {
  const H = new DataView(B), jl = H.getUint32(4, true), at = 16 + jl; if (H.getUint32(0, false) !== 0x43564D31) throw new Error('not a car file'); const J = JSON.parse(new TextDecoder().decode(new Uint8Array(B, 16, jl))), A = J.arrays, n = J.vertices;
  const pos = new Float32Array(B, at + A.pos.at, n * 3), n8 = new Int8Array(B, at + A.nrm.at, n * 4), tan = new Int8Array(B, at + A.tan.at, n * 4), uv = new Float32Array(B, at + A.uv.at, n * 2), idx = new Uint32Array(B, at + A.index.at, J.indices), nrm = new Float32Array(n * 3); for (let i = 0; i < n; i++) for (let k = 0; k < 3; k++) nrm[i * 3 + k] = n8[i * 4 + k] / 127;
  const parts = J.parts.map((p, i) => ({ ...p, no: i, paint: J.mats[p.mat].sheet === true }));
  const c = new Car(J.car, pos, nrm, uv, idx, parts, { show: p => p.kind !== 'effect' && !(p.switch && p.switch[1] !== 0), tan, ...o }); c.cvm = J; c.tex = J.tex.map(t => ({ ...t, data: new Uint8Array(B, at + t.at, t.size) })); return c; }
export class Car {
  // o.show(part) -> is it seen on the intact car; o.shell(part) -> large bodywork (used as an occluder for projections)
  constructor(name, pos, nrm, uv, idx, parts, o = {}) {
    Object.assign(this, { name, pos, nrm, uv, idx, parts, o }); const t0 = performance.now(); this.pad = o.pad || 10 / 4096; this.unit = o.unit || 1;
    this.shown = parts.filter(p => o.show ? o.show(p) : true);
    const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (const p of this.shown) { p.lo = [1e9, 1e9, 1e9]; p.hi = [-1e9, -1e9, -1e9]; for (let i = p.first; i < p.first + p.count; i++) for (let k = 0; k < 3; k++) { const v = pos[idx[i] * 3 + k]; if (v < p.lo[k]) p.lo[k] = v; if (v > p.hi[k]) p.hi[k] = v; }
      if (p.paint) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], p.lo[k]); hi[k] = Math.max(hi[k], p.hi[k]); } }
    this.lo = lo; this.hi = hi; this.mid = lo.map((x, i) => (x + hi[i]) / 2); this.radius = V.len(V.sub(hi, lo)) / 2;
    this.buildTriangles(); this.buildIslands(); this.buildFins(); this.buildEdges(); this.buildBVH();
    this.ms = performance.now() - t0;
  }
  // paint triangles only: T = [a,b,c] vertex numbers, slice 0/1 by the handedness of the UV mapping against the outward winding
  buildTriangles() {
    const { pos, nrm, uv, idx } = this, tan = this.o.tan, T = [], S = [], PT = []; let flipped = 0, flat = 0, odd = 0;
    const more = [], made = new Map(), nv0 = pos.length / 3, moved = (v, x, y) => { const k = v + ',' + x + ',' + y; let q = made.get(k); if (q === undefined) { q = nv0 + more.length; more.push([v, x, y]); made.set(k, q); } return q; }, TW = []; this.folded = 0; this.badUv = 0;
    this.shown.forEach((p, pi) => { p.id = pi; if (!p.paint) return;
      for (let i = p.first; i < p.first + p.count; i += 3) { let a = idx[i], b = idx[i + 1], c = idx[i + 2]; if (a === b || b === c || a === c) continue;
        const A = a * 3, B = b * 3, C = c * 3, e1 = [pos[B] - pos[A], pos[B + 1] - pos[A + 1], pos[B + 2] - pos[A + 2]], e2 = [pos[C] - pos[A], pos[C + 1] - pos[A + 1], pos[C + 2] - pos[A + 2]], g = V.cross(e1, e2);
        // the slice follows the index order of the game's own mesh (that is what the pixel shader sees), the outward side follows the normals
        const d = (uv[b * 2] - uv[a * 2]) * (uv[c * 2 + 1] - uv[a * 2 + 1]) - (uv[b * 2 + 1] - uv[a * 2 + 1]) * (uv[c * 2] - uv[a * 2]); if (Math.abs(d) < 1e-10) { flat++; continue; }
        const m = [0, 1, 2].map(k => nrm[A + k] + nrm[B + k] + nrm[C + k]); if (V.dot(g, m) < 0) { const x = b; b = c; c = x; flipped++; }
        // .cvm: the sign of the tangent, because that is what the game's vertex data gives the pixel shader (render.md 3.8); it equals the handedness of the UVs but for 0.3 %
        const w = tan ? tan[idx[i] * 4 + 3] : 0, sl = w ? (w > 0 ? 0 : 1) : d > 0 ? 0 : 1; if (w && (w > 0) !== (d > 0)) odd++;
        const U = [a, b, c].map(v => uv[v * 2]), W = [a, b, c].map(v => uv[v * 2 + 1]), x0 = Math.min(...U), x1 = Math.max(...U), y0 = Math.min(...W), y1 = Math.max(...W), E = .002; if (!(x1 - x0 < 1.5 && y1 - y0 < 1.5)) { this.badUv++; continue; }
        if (x0 >= -E && x1 <= 1 + E && y0 >= -E && y1 <= 1 + E) { T.push(a, b, c); S.push(sl); PT.push(pi); TW.push(-1); continue; }
        this.folded++; let first = -1; for (let i = Math.floor(x0 + E); i < x1 - E; i++) for (let j = Math.floor(y0 + E); j < y1 - E; j++) { TW.push(first); if (first < 0) first = S.length; T.push(moved(a, -i, -j), moved(b, -i, -j), moved(c, -i, -j)); S.push(sl); PT.push(pi); } } }); this.oddSign = odd;
    if (more.length) { const g = (A, k) => { const B = new Float32Array(A.length + more.length * k); B.set(A); more.forEach(([v], i) => { for (let j = 0; j < k; j++) B[A.length + i * k + j] = A[v * k + j]; }); return B; }; this.pos = g(pos, 3); this.nrm = g(nrm, 3); this.uv = g(uv, 2); more.forEach(([, x, y], i) => { this.uv[(nv0 + i) * 2] += x; this.uv[(nv0 + i) * 2 + 1] += y; }); }
    const n = S.length, order = new Uint32Array(n).map((_, i) => i).sort((x, y) => S[x] - S[y] || x - y);
    this.tri = new Uint32Array(n * 3); this.slice = new Uint8Array(n); this.triPart = new Uint16Array(n); const at = new Uint32Array(n); order.forEach((o, i) => { at[o] = i; this.tri.set([T[o * 3], T[o * 3 + 1], T[o * 3 + 2]], i * 3); this.slice[i] = S[o]; this.triPart[i] = PT[o]; }); this.twins = []; TW.forEach((f, i) => { if (f >= 0) this.twins.push([at[f], at[i]]); });
    this.nTri = n; this.nSlice0 = S.filter(s => !s).length; this.flipped = flipped; this.flat = flat;
    // weld by place (1/256 unit), for the neighbours in space
    { const { pos, nrm } = this;
    const map = new Map(), w = this.weld = new Uint32Array(this.pos.length / 3), rep = []; w.fill(0xffffffff);
    for (const v of this.tri) { if (w[v] !== 0xffffffff) continue; const k = Math.round(pos[v * 3] * 256) + ',' + Math.round(pos[v * 3 + 1] * 256) + ',' + Math.round(pos[v * 3 + 2] * 256); let r = map.get(k); if (r === undefined) { r = rep.length; map.set(k, r); rep.push(v); } w[v] = r; }
    this.nWeld = rep.length; this.rep = Uint32Array.from(rep);
    const N = this.wn = new Float32Array(rep.length * 3); for (let t = 0; t < n; t++) { const [a, b, c] = this.tri.subarray(t * 3, t * 3 + 3); for (const v of [a, b, c]) for (let k = 0; k < 3; k++) N[w[v] * 3 + k] += nrm[v * 3 + k]; }
    for (let i = 0; i < rep.length; i++) { const l = Math.hypot(N[i * 3], N[i * 3 + 1], N[i * 3 + 2]) || 1; N[i * 3] /= l; N[i * 3 + 1] /= l; N[i * 3 + 2] /= l; } }
  }
  // islands of the sheet (same slice, joined through equal place + uv), and the open edges of them
  buildIslands() {
    const { tri, uv, weld, slice, nTri } = this, key = new Map(), nodeOf = new Uint32Array(nTri * 3); let n = 0;
    for (let i = 0; i < nTri * 3; i++) { const v = tri[i], k = slice[i / 3 | 0] + '/' + weld[v] + '/' + Math.round(uv[v * 2] * 8192) + ',' + Math.round(uv[v * 2 + 1] * 8192); let q = key.get(k); if (q === undefined) { q = n++; key.set(k, q); } nodeOf[i] = q; }
    const p = new Uint32Array(n).map((_, i) => i), find = x => { while (p[x] !== x) { p[x] = p[p[x]]; x = p[x]; } return x; };
    const E = new Map(); for (let t = 0; t < nTri; t++) for (let k = 0; k < 3; k++) { const a = nodeOf[t * 3 + k], b = nodeOf[t * 3 + (k + 1) % 3]; p[find(a)] = find(b); const q = a < b ? a * 4194304 + b : b * 4194304 + a; E.set(q, (E.get(q) || 0) + 1); }
    const open = []; for (let t = 0; t < nTri; t++) for (let k = 0; k < 3; k++) { const a = nodeOf[t * 3 + k], b = nodeOf[t * 3 + (k + 1) % 3]; if (E.get(a < b ? a * 4194304 + b : b * 4194304 + a) === 1) open.push(t * 3 + k); }
    const ids = new Map(); this.island = new Uint32Array(nTri); for (let t = 0; t < nTri; t++) { const r = find(nodeOf[t * 3]); let i = ids.get(r); if (i === undefined) { i = ids.size; ids.set(r, i); } this.island[t] = i; }
    this.nIsland = ids.size; this.open = open; this.nodeOf = nodeOf; this.nNode = n;
  }
  // The mesh that is drawn INTO the sheet: every triangle, plus "fins": the open edges pushed outwards by `pad`, carrying the values of the edge. So every pass paints its own seam padding.
  // vertex = pos3 nrm3 uv2 order1 part1 ; order = depth: inside < fin near < fin far.   Triangle t owns the vertices [vfirst[t], vfirst[t]+vcount[t])
  buildFins() {
    const { tri, pos, nrm, uv, open, nTri, nodeOf, pad, triPart, slice } = this, F = 10, fins = Array.from({ length: nTri }, () => null), at = new Map();
    for (const i of open) { const t = i / 3 | 0, k = i % 3; (fins[t] = fins[t] || []).push(k); const a = nodeOf[i], b = nodeOf[t * 3 + (k + 1) % 3]; const nn = this.outward(t, k); (at.get(a) || at.set(a, []).get(a)).push([1, nn, i]); (at.get(b) || at.set(b, []).get(b)).push([0, nn, i]); }
    const caps = Array.from({ length: nTri }, () => null); let nc = 0;
    for (const [node, l] of at) { const ins = l.filter(x => !x[0]), outs = l.filter(x => x[0]); if (ins.length !== 1 || outs.length !== 1) { for (const x of l) { const t = x[2] / 3 | 0; (caps[t] = caps[t] || []).push([x[2], node, x[1], null]); nc++; } continue; } const t = ins[0][2] / 3 | 0; (caps[t] = caps[t] || []).push([ins[0][2], node, ins[0][1], outs[0][1]]); nc++; }
    let nv = 0; for (let t = 0; t < nTri; t++) nv += 3 + (fins[t] ? fins[t].length * 6 : 0) + (caps[t] ? caps[t].length * 6 : 0);
    const A = this.sheet = new Float32Array(nv * F), vf = this.vfirst = new Uint32Array(nTri), vc = this.vcount = new Uint32Array(nTri); let o = 0;
    const put = (v, du, dv, z, part) => { A[o++] = pos[v * 3]; A[o++] = pos[v * 3 + 1]; A[o++] = pos[v * 3 + 2]; A[o++] = nrm[v * 3]; A[o++] = nrm[v * 3 + 1]; A[o++] = nrm[v * 3 + 2]; A[o++] = uv[v * 2] + du; A[o++] = uv[v * 2 + 1] + dv; A[o++] = z; A[o++] = part; };
    this.finVerts = 0;
    for (let t = 0; t < nTri; t++) { const s0 = o / F, part = triPart[t]; vf[t] = s0; for (let k = 0; k < 3; k++) put(tri[t * 3 + k], 0, 0, 0, part);
      if (fins[t]) for (const k of fins[t]) { const a = tri[t * 3 + k], b = tri[t * 3 + (k + 1) % 3], n = this.outward(t, k), x = n[0] * pad, y = n[1] * pad; put(a, 0, 0, 0, part + .5); put(b, x, y, 1, part + .5); put(b, 0, 0, 0, part + .5); put(a, 0, 0, 0, part + .5); put(a, x, y, 1, part + .5); put(b, x, y, 1, part + .5); }
      if (caps[t]) for (const [i, node, n1, n2] of caps[t]) { const v = nodeOf[i] === node ? tri[i] : tri[(i / 3 | 0) * 3 + (i % 3 + 1) % 3]; let m; if (n2) { m = [n1[0] + n2[0], n1[1] + n2[1]]; } else { m = n1; } const l = Math.hypot(m[0], m[1]); if (l < 1e-3) m = [0, 0]; else m = [m[0] / l, m[1] / l]; const e = n2 || n1;
          put(v, 0, 0, 0, part + .5); put(v, n1[0] * pad, n1[1] * pad, 1, part + .5); put(v, m[0] * pad, m[1] * pad, 1, part + .5); put(v, 0, 0, 0, part + .5); put(v, m[0] * pad, m[1] * pad, 1, part + .5); put(v, e[0] * pad, e[1] * pad, 1, part + .5); }
      vc[t] = o / F - s0; this.finVerts += vc[t] - 3; }
    this.nSheet = nv; this.split = this.nSlice0 < nTri ? vf[this.nSlice0] : nv; this.setRank(null);
  }
  // who owns a texel that several triangles use: the one with the lowest depth. order column = 0.02 + 0.46 * rank (inside), 0.5 .. 0.97 + 0.01 * rank (seam fins, near .. far)
  setRank(score) { const { nTri, vfirst, vcount, sheet } = this, r = new Float32Array(nTri); if (score) { const o = Array.from({ length: nTri }, (_, i) => i).sort((a, b) => score[b] - score[a]); o.forEach((t, i) => r[t] = i / nTri); } else for (let t = 0; t < nTri; t++) r[t] = t / nTri;
    for (let t = 0; t < nTri; t++) for (let i = 0; i < vcount[t]; i++) { const q = (vfirst[t] + i) * 10; if (i < 3) sheet[q + 8] = .02 + .46 * r[t]; else { const far = sheet[q + 8] >= 1 || sheet[q + 8] > .7; sheet[q + 8] = (far ? .97 : .5) + .01 * r[t]; } } this.rank = r; }   // + rank: parts that lie on each other in the layout have the same padding too, the same one must win everywhere
  outward(t, k) { const { tri, uv } = this, a = tri[t * 3 + k] * 2, b = tri[t * 3 + (k + 1) % 3] * 2, c = tri[t * 3 + (k + 2) % 3] * 2; let x = uv[b + 1] - uv[a + 1], y = uv[a] - uv[b]; const l = Math.hypot(x, y) || 1; x /= l; y /= l; if ((uv[c] - uv[a]) * x + (uv[c + 1] - uv[a + 1]) * y > 0) { x = -x; y = -y; } return [x, y]; }
  // sharp outward edges (for wear): per triangle edge the angle to the neighbour in space; open edges of the shell count as sharp
  buildEdges() {
    const { tri, weld, nTri, pos } = this, E = new Map(), fn = this.fn = new Float32Array(nTri * 3);
    for (let t = 0; t < nTri; t++) { const [a, b, c] = [0, 1, 2].map(k => tri[t * 3 + k] * 3), n = V.norm(V.cross([0, 1, 2].map(k => pos[b + k] - pos[a + k]), [0, 1, 2].map(k => pos[c + k] - pos[a + k]))); fn.set(n, t * 3);
      for (let k = 0; k < 3; k++) { const x = weld[tri[t * 3 + k]], y = weld[tri[t * 3 + (k + 1) % 3]]; if (x === y) continue; const q = x < y ? x * 4194304 + y : y * 4194304 + x; const l = E.get(q); if (l) l.push(t * 3 + k); else E.set(q, [t * 3 + k]); } }
    this.edgeSharp = new Float32Array(nTri * 3); let sharp = 0, rim = 0;
    for (const l of E.values()) { if (l.length === 1) { this.edgeSharp[l[0]] = .55; rim++; continue; }
      if (l.length > 2) continue; const [i, j] = l, t = i / 3 | 0, u = j / 3 | 0, n = [fn[t * 3], fn[t * 3 + 1], fn[t * 3 + 2]], m = [fn[u * 3], fn[u * 3 + 1], fn[u * 3 + 2]], c = V.dot(n, m), opp = tri[u * 3 + (j % 3 + 2) % 3] * 3, a = tri[i] * 3, side = V.dot(n, [0, 1, 2].map(k => pos[opp + k] - pos[a + k]));
      if (side < 0 && c < .966) { const s = Math.min(1, (1 - c) / .5); this.edgeSharp[i] = s; this.edgeSharp[j] = s; sharp++; } }
    this.edgeCount = { sharp, rim };
  }
  // BVH over the paint triangles (picking, brush, which triangles a layer touches)
  buildBVH() {
    const { tri, pos, nTri } = this, C = new Float32Array(nTri * 3), B = this.tbox = new Float32Array(nTri * 6);
    for (let t = 0; t < nTri; t++) for (let k = 0; k < 3; k++) { const x = pos[tri[t * 3] * 3 + k], y = pos[tri[t * 3 + 1] * 3 + k], z = pos[tri[t * 3 + 2] * 3 + k]; B[t * 6 + k] = Math.min(x, y, z); B[t * 6 + 3 + k] = Math.max(x, y, z); C[t * 3 + k] = (x + y + z) / 3; }
    const ord = this.bt = new Uint32Array(nTri).map((_, i) => i), box = [], info = []; // node: box 6, info [first,count] or [-(left), right]
    const build = (a, b) => { const me = info.length; info.push(null); const l = [1e9, 1e9, 1e9], h = [-1e9, -1e9, -1e9], cl = [1e9, 1e9, 1e9], ch = [-1e9, -1e9, -1e9];
      for (let i = a; i < b; i++) { const t = ord[i]; for (let k = 0; k < 3; k++) { l[k] = Math.min(l[k], B[t * 6 + k]); h[k] = Math.max(h[k], B[t * 6 + 3 + k]); cl[k] = Math.min(cl[k], C[t * 3 + k]); ch[k] = Math.max(ch[k], C[t * 3 + k]); } }
      box[me] = [...l, ...h]; if (b - a <= 6) { info[me] = [a, b - a]; return me; }
      let ax = 0; for (let k = 1; k < 3; k++) if (ch[k] - cl[k] > ch[ax] - cl[ax]) ax = k; const m = (a + b) >> 1; const s = ord.subarray(a, b); s.sort((x, y) => C[x * 3 + ax] - C[y * 3 + ax]);
      const L = build(a, m), R = build(m, b); info[me] = [-L, R]; return me; };
    build(0, nTri); this.bbox = new Float32Array(box.flat()); this.binfo = new Int32Array(info.flat());
  }
  ray(o, d, tmax = 1e9, want) { // nearest front face hit {t, tri, p, n, bary}
    const { bbox: X, binfo: I, bt, tri, pos, nrm } = this, st = [0], inv = d.map(v => 1 / (v || 1e-12)); let best = tmax, hit = -1, hu = 0, hv = 0;
    while (st.length) { const q = st.pop(), b = q * 6; let t0 = 0, t1 = best; for (let k = 0; k < 3; k++) { let a = (X[b + k] - o[k]) * inv[k], c = (X[b + 3 + k] - o[k]) * inv[k]; if (a > c) { const s = a; a = c; c = s; } if (a > t0) t0 = a; if (c < t1) t1 = c; } if (t0 > t1) continue;
      if (I[q * 2] < 0 || (I[q * 2] === 0 && q !== 0 && I[q * 2 + 1] > bt.length)) { st.push(-I[q * 2], I[q * 2 + 1]); continue; }
      const f = I[q * 2], n = I[q * 2 + 1];
      for (let i = f; i < f + n; i++) { const t = bt[i]; if (want && !want(t)) continue; const a = tri[t * 3] * 3, c = tri[t * 3 + 1] * 3, e = tri[t * 3 + 2] * 3, e1x = pos[c] - pos[a], e1y = pos[c + 1] - pos[a + 1], e1z = pos[c + 2] - pos[a + 2], e2x = pos[e] - pos[a], e2y = pos[e + 1] - pos[a + 1], e2z = pos[e + 2] - pos[a + 2];
        const px = d[1] * e2z - d[2] * e2y, py = d[2] * e2x - d[0] * e2z, pz = d[0] * e2y - d[1] * e2x, det = e1x * px + e1y * py + e1z * pz; if (det < 1e-9) continue; const id = 1 / det, sx = o[0] - pos[a], sy = o[1] - pos[a + 1], sz = o[2] - pos[a + 2], u = (sx * px + sy * py + sz * pz) * id; if (u < 0 || u > 1) continue;
        const qx = sy * e1z - sz * e1y, qy = sz * e1x - sx * e1z, qz = sx * e1y - sy * e1x, v = (d[0] * qx + d[1] * qy + d[2] * qz) * id; if (v < 0 || u + v > 1) continue; const tt = (e2x * qx + e2y * qy + e2z * qz) * id; if (tt > 1e-5 && tt < best) { best = tt; hit = t; hu = u; hv = v; } } }
    if (hit < 0) return null; const [a, b, c] = [0, 1, 2].map(k => tri[hit * 3 + k] * 3), w = 1 - hu - hv; return { t: best, tri: hit, p: V.add(o, V.mul(d, best)), n: V.norm([0, 1, 2].map(k => nrm[a + k] * w + nrm[b + k] * hu + nrm[c + k] * hv)), part: this.triPart[hit], bary: [w, hu, hv] };
  }
  // triangles whose box meets the box [lo,hi] (then test(t) decides)
  query(lo, hi, test, out = []) {
    const { bbox: X, binfo: I, bt, tbox: B } = this, st = [0];
    while (st.length) { const q = st.pop(), b = q * 6; if (X[b] > hi[0] || X[b + 1] > hi[1] || X[b + 2] > hi[2] || X[b + 3] < lo[0] || X[b + 4] < lo[1] || X[b + 5] < lo[2]) continue;
      if (I[q * 2] < 0) { st.push(-I[q * 2], I[q * 2 + 1]); continue; }
      for (let i = I[q * 2], e = i + I[q * 2 + 1]; i < e; i++) { const t = bt[i], c = t * 6; if (B[c] > hi[0] || B[c + 1] > hi[1] || B[c + 2] > hi[2] || B[c + 3] < lo[0] || B[c + 4] < lo[1] || B[c + 5] < lo[2]) continue; if (!test || test(t)) out.push(t); } }
    return out;
  }
  // nearest point of triangle t to p -> squared distance
  dist2(t, p) { const { tri, pos } = this, g = k => { const i = tri[t * 3 + k] * 3; return [pos[i], pos[i + 1], pos[i + 2]]; }, a = g(0), b = g(1), c = g(2), ab = V.sub(b, a), ac = V.sub(c, a), ap = V.sub(p, a), d1 = V.dot(ab, ap), d2 = V.dot(ac, ap);
    const L = q => { const x = V.sub(p, q); return V.dot(x, x); }; if (d1 <= 0 && d2 <= 0) return L(a); const bp = V.sub(p, b), d3 = V.dot(ab, bp), d4 = V.dot(ac, bp); if (d3 >= 0 && d4 <= d3) return L(b); const vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return L(V.add(a, V.mul(ab, d1 / (d1 - d3))));
    const cp = V.sub(p, c), d5 = V.dot(ab, cp), d6 = V.dot(ac, cp); if (d6 >= 0 && d5 <= d6) return L(c); const vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return L(V.add(a, V.mul(ac, d2 / (d2 - d6)))); const va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return L(V.add(b, V.mul(V.sub(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6)))));
    const den = 1 / (va + vb + vc); return L(V.add(a, V.add(V.mul(ab, vb * den), V.mul(ac, vc * den)))); }
}
