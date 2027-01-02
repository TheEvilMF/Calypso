// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The car in 3D for the Paint Shop. WebGL2, no third-party code.   See our notes section 5 for the interface.
import { parseCvm, uploadTexture, uploadLevel, parseLight, Picker } from './cvm.js';
import * as S from './shaders.js';

// ---- small vector / matrix helpers (matrices are column-major, as GL wants them)
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], mulS = (a, k) => [a[0] * k, a[1] * k, a[2] * k], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], unit = a => mulS(a, 1 / (Math.hypot(...a) || 1));
export const vec = { sub, add, mul: mulS, dot, cross, unit };
function mul4(a, b) { const r = new Float32Array(16); for (let c = 0; c < 4; c++) for (let i = 0; i < 4; i++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + i] * b[c * 4 + k]; r[c * 4 + i] = s; } return r; }
function look(e, t, up = [0, 0, 1]) { const f = unit(sub(t, e)), s = unit(cross(f, up)), u = cross(s, f); return new Float32Array([s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, -dot(s, e), -dot(u, e), dot(f, e), 1]); }
function persp(fov, asp, n, f) { const k = 1 / Math.tan(fov / 2); return new Float32Array([k / asp, 0, 0, 0, 0, k, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0]); }
function ortho(r, n, f) { return new Float32Array([1 / r, 0, 0, 0, 0, 1 / r, 0, 0, 0, 0, -2 / (f - n), 0, 0, 0, -(f + n) / (f - n), 1]); }
function inv4(m) {
  const r = new Float64Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]), a = Float64Array.from(m);
  for (let c = 0; c < 4; c++) {
    let p = c; for (let i = c; i < 4; i++) if (Math.abs(a[c * 4 + i]) > Math.abs(a[c * 4 + p])) p = i;
    for (let k = 0; k < 4; k++) { [a[k * 4 + c], a[k * 4 + p]] = [a[k * 4 + p], a[k * 4 + c]]; [r[k * 4 + c], r[k * 4 + p]] = [r[k * 4 + p], r[k * 4 + c]]; }
    const d = a[c * 4 + c]; for (let k = 0; k < 4; k++) { a[k * 4 + c] /= d; r[k * 4 + c] /= d; }
    for (let i = 0; i < 4; i++) if (i !== c) { const q = a[c * 4 + i]; for (let k = 0; k < 4; k++) { a[k * 4 + i] -= q * a[k * 4 + c]; r[k * 4 + i] -= q * r[k * 4 + c]; } }
  }
  return Float32Array.from(r);
}

const DOME = 6.5, FAR = 55;          // height of the camera that took the levels' pictures, in feet (GUESS from the width of the road markings below it); from here on the picture stands upright
const KIND = { paint: 0, metal: 1, chrome: 2, glass: 3, tyre: 4, light: 5, rim: 6, effect: 7 };
// columns: right, up, forward of each cube face
const FACES = [[0, 0, -1, 0, -1, 0, 1, 0, 0], [0, 0, 1, 0, -1, 0, -1, 0, 0], [1, 0, 0, 0, 0, 1, 0, 1, 0], [1, 0, 0, 0, 0, -1, 0, -1, 0], [1, 0, 0, 0, -1, 0, 0, 0, 1], [-1, 0, 0, 0, -1, 0, 0, 0, -1]];

// lamps: centre, half width vector, half height vector, colour. cross(u, v) points at the car
const aim = (c, w, h, e, t = [0, 0, 1], roll = [0, 0, 1]) => { const n = unit(sub(t, c)), u = unit(Math.abs(n[2]) > .95 ? [1, 0, 0] : cross(roll, n)), v = cross(n, u); return { c, u: mulS(u, w), v: mulS(v, h), e }; };
export const ROOMS = {
  // the Paint Shop's own room (editor.md 3): neutral white light on the car, red only from the lines on walls and floor
  booth: { id: 4, floor: 4, horizon: .34, back: [.002, .0018, .0018], sharp: -2, expo: 1.18, lamps: [
    { c: [-2.9, 0, 13.5], u: [.8, 0, 0], v: [0, -10.5, 0], e: [6.2, 6.1, 5.95] }, { c: [2.9, 0, 13.5], u: [.8, 0, 0], v: [0, -10.5, 0], e: [6.2, 6.1, 5.95] }, aim([-16, 6, 8.5], 9, 1.5, [5.0, 4.95, 4.85]), aim([16, 5, 8.0], 9, 1.2, [3.9, 3.85, 3.8]), aim([-3, 21, 7.5], 7, 1.5, [3.8, 3.75, 3.7]), aim([7, -21, 8], 6, 1.3, [2.8, 2.75, 2.7])] },
  studio: { id: 0, floor: 0, back: [.105, .108, .118], sharp: -1, expo: 1.05, lamps: [
    { c: [-2.7, 0, 13], u: [.9, 0, 0], v: [0, -10, 0], e: [7.6, 7.7, 8.0] }, { c: [2.7, 0, 13], u: [.9, 0, 0], v: [0, -10, 0], e: [7.6, 7.7, 8.0] }, aim([-17, 3, 6.5], 9, 1.6, [5.2, 5.25, 5.5]), aim([17, -1, 6.0], 9, 1.2, [3.8, 3.85, 4.0]), aim([4, 21, 7], 6, 1.6, [4.2, 4.2, 4.2]), aim([-9, -20, 8], 5, 1.6, [3.8, 3.9, 4.2])] },
  garage: { id: 1, floor: 1, back: [.018, .016, .015], sharp: 1.6, expo: 1.5, lamps: [
    { c: [-3.6, 0, 11], u: [.35, 0, 0], v: [0, -8, 0], e: [9, 9.6, 9.8] }, { c: [3.6, 0, 11], u: [.35, 0, 0], v: [0, -8, 0], e: [9, 9.6, 9.8] }, aim([-15, 13, 7], 1.6, 1.6, [15, 8.5, 3.8]), aim([15, -9, 6], 1.3, 1.3, [15, 7.2, 2.8]), aim([12, 17, 5], 4, .5, [1.6, 2.0, 2.6])] },
  desert: { id: 2, floor: 2, back: [.50, .26, .13], sharp: .6, expo: .95, lamps: [aim([-26, 19, 6.5], 3.0, 3.0, [34, 19, 8.5]), { c: [0, 0, 26], u: [16, 0, 0], v: [0, -16, 0], e: [.16, .20, .36] }] },
  night: { id: 3, floor: 3, back: [.010, .008, .016], sharp: 1.2, expo: 1.6, lamps: [
    aim([-14, 6, 4.5], 7, .35, [13, .5, 3.6]), aim([14, 4, 5], 7, .35, [.4, 5.5, 13]), { c: [0, 1, 12], u: [1.6, 0, 0], v: [0, -6, 0], e: [2.6, 2.8, 3.4] }, aim([2, 20, 6], 4, .4, [7, 5.2, 3.4]), aim([3, -19, 7], 5, .4, [6, .6, 5])] },
};
// One finish for the whole paint, for try-outs; the paint engine's own finish texture replaces it (useSheet). The same four numbers as the engine's list (engine.js FINISH): rough, metal, coat (clear lacquer), effect .502 none, to 1 pearl, to 0 glows.
// over = [r, g, b, amount] a colour of its own; factory = the game's dull paint with its own gloss mask. Carbon, rust, brushed grain are pictures: the engine draws them into the sheets
export const FINISHES = {
  factory: { factory: true, rough: 1, metal: 0, coat: 0 }, gloss: { rough: .42, metal: 0, coat: 1 }, satin: { rough: .52, metal: 0, coat: .12 }, matt: { rough: .88, metal: 0, coat: 0 }, metallic: { rough: .40, metal: .72, coat: 1 }, candy: { rough: .24, metal: 1, coat: 1 },
  pearl: { rough: .38, metal: .30, coat: 1, effect: .69 }, flip: { rough: .36, metal: .45, coat: 1, effect: 1 }, chrome: { rough: .05, metal: 1, coat: 0, over: [.90, .91, .93, 1] }, gold: { rough: .20, metal: 1, coat: 0, over: [1.0, .68, .26, 1] }, brushed: { rough: .36, metal: 1, coat: 0, over: [.72, .73, .75, 1] }, glow: { rough: .60, metal: 0, coat: 0, effect: 0 },
};
// How bright the game makes a level: the middle of the exposures the port wrote down in 596 matches and tests on this PC (view3d.md 11). The game moves it all the time, about 30 % up and down
export const EXPOSURE = { arena: 1.54, canals: 1.24, chase: 1.22, city: 2.31, park: 2.43, rooftops: 1.78, suburbs: 1.19, times: 1.89 };
// where the camera stands: [turn (0 = in front of the car, -90 degrees = its left side), height angle]
export const VIEWS = { left: [-1.5708, .05], front: [0, .07], right: [1.5708, .05], back: [3.1416, .09], top: [-1.5708, 1.5], three: [-.72, .17], rear: [2.42, .20], low: [-.60, .03], high: [-.80, .62] };

// all shaders are handed to the driver at once: it builds them side by side
const PROGRAMS = [['room', S.FULL, S.ROOM_FS], ['copy', S.FULL, S.COPY_FS], ['blur', S.FULL, S.BLUR_FS], ['lut', S.FULL, S.LUT_FS], ['car', S.CAR_VS, S.CAR_FS], ['carM', S.CAR_VS, S.CARM_FS], ['depth', S.DEPTH_VS, S.DEPTH_FS], ['depthcut', S.DEPTH_VS, S.DEPTHCUT_FS], ['aov', S.AOV_VS, S.AOV_FS], ['aof', S.FULL, S.AOF_FS], ['aon', S.FULL, S.AON_FS],
  ['lit', S.FULL, S.LIT_FS], ['floor', S.FLOOR_VS, S.FLOOR_FS], ['back', S.FULL, S.BACK_FS], ['down', S.FULL, S.DOWN_FS], ['up', S.FULL, S.UP_FS], ['post', S.FULL, S.POST_FS], ['mix', S.FULL, S.MIX_FS], ['decal', S.DECAL_VS, S.DECAL_FS]];
const begin = (gl, L = PROGRAMS) => Object.fromEntries(L.map(([n, v, f]) => { const p = gl.createProgram(), sh = [[gl.VERTEX_SHADER, v], [gl.FRAGMENT_SHADER, f]].map(([t, x]) => { const h = gl.createShader(t); gl.shaderSource(h, S.HEAD + x); gl.compileShader(h); gl.attachShader(p, h); return h; }); ['aPos', 'aNrm', 'aTan', 'aUv', 'aUv1', 'aCol'].forEach((a, i) => gl.bindAttribLocation(p, i, a)); gl.linkProgram(p); return [n, { p, sh }]; }));
const context = (canvas, o) => { const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, depth: false, powerPreference: 'high-performance', preserveDrawingBuffer: !!o.keep }); if (!gl) throw new Error('WebGL2 is not available'); return gl; };

export class CarView {
  // the way to start: the page stays alive while the driver builds the shaders (only slow the very first time, the browser keeps them)
  static async create(canvas, o = {}) { const gl = o.gl || context(canvas, o), x = gl.getExtension('KHR_parallel_shader_compile'), begun = begin(gl); if (x) while (Object.values(begun).some(q => !gl.getProgramParameter(q.p, x.COMPLETION_STATUS_KHR))) await new Promise(r => setTimeout(r, 8)); return new CarView(canvas, { ...o, gl, begun }); }
  constructor(canvas, o = {}) {
    const gl = this.gl = o.gl || context(canvas, o); this.canvas = canvas;
    this.ext = { float: gl.getExtension('EXT_color_buffer_float'), blend: gl.getExtension('EXT_float_blend'), lin: gl.getExtension('OES_texture_float_linear'), aniso: gl.getExtension('EXT_texture_filter_anisotropic') };
    if (!this.ext.float) throw new Error('this graphics chip cannot draw into float textures');
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); this.void = gl.createVertexArray();
    this.samples = Math.min(o.samples ?? 4, Math.max(0, ...(gl.getInternalformatParameter(gl.RENDERBUFFER, gl.RGBA16F, gl.SAMPLES) || [0])));
    this.cam = { yaw: -.72, pitch: .17, dist: 21, target: [0, 0, 0], fov: 30 * Math.PI / 180 };
    this.finish = { ...FINISHES.gloss }; this.wear = 0; this.dirt = 1; this.lightsOn = false; this.hover = -1; this.cursor = null; this.aoMix = 1; this.rimColor = [.67, .67, .67]; this.expo = 1; this.glow = .55; this.paintGlow = .2; this.sunlight = 1; this.area = [.62, .74]; this.shift = [0, 0]; this.aside = null; this.fly = null; this.levels = {};
    this.P = this.programs(o.begun || begin(gl)); { const n = 64, b = new Uint8Array(n * n * n), t = this.n3 = gl.createTexture(), T = gl.TEXTURE_3D; let k = 20121222; for (let i = 0; i < b.length; i++) { k = (Math.imul(k, 1664525) + 1013904223) >>> 0; b[i] = k >>> 24; } gl.bindTexture(T, t); gl.texStorage3D(T, 1, gl.R8, n, n, n); gl.texSubImage3D(T, 0, 0, 0, 0, n, n, n, gl.RED, gl.UNSIGNED_BYTE, b); gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, gl.LINEAR); }
    this.fb = gl.createFramebuffer(); this.fb2 = gl.createFramebuffer(); this.grey = this.solid(128, 128, 255, 128); this.none = this.make2d(1, 1, gl.RGBA8, { layers: 1 });
    this.lut = this.make2d(64, 64, gl.RGBA16F); this.pass('lut', this.lut, 64, 64, {});
    this.setRoom(o.room || 'booth');
  }

  // ---- GL helpers
  programs(begun) {
    const gl = this.gl, P = {};
    for (const [name, { p, sh }] of Object.entries(begun)) {
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) { const h = sh.find(h => !gl.getShaderParameter(h, gl.COMPILE_STATUS)), l = (h ? gl.getShaderInfoLog(h) : gl.getProgramInfoLog(p)) || '', n = +(/0:(\d+)/.exec(l) || [0, 1])[1]; throw new Error(name + ': ' + l + (h ? '\n' + gl.getShaderSource(h).split('\n').slice(Math.max(0, n - 2), n + 1).join('\n') : '')); }
      const u = {}; let unit = 0; gl.useProgram(p);
      for (let i = 0, n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i < n; i++) {
        const a = gl.getActiveUniform(p, i), k = a.name.replace('[0]', ''), l = gl.getUniformLocation(p, a.name), e = { l, type: a.type, size: a.size, unit: -1 };
        if ([gl.SAMPLER_2D, gl.SAMPLER_2D_ARRAY, gl.SAMPLER_CUBE, gl.SAMPLER_2D_SHADOW, gl.SAMPLER_3D].includes(a.type)) { e.unit = unit; gl.uniform1i(l, unit++); e.target = a.type === gl.SAMPLER_CUBE ? gl.TEXTURE_CUBE_MAP : a.type === gl.SAMPLER_2D_ARRAY ? gl.TEXTURE_2D_ARRAY : a.type === gl.SAMPLER_3D ? gl.TEXTURE_3D : gl.TEXTURE_2D; }
        u[k] = e;
      }
      for (const h of sh) gl.deleteShader(h); P[name] = { p, u, name };
    }
    return P;
  }
  addProgram(name, vs, fs) { Object.assign(this.P, this.programs(begin(this.gl, [[name, vs, fs]]))); return this.P[name]; }          // for tests (same.html)
  use(pr) { this.gl.useProgram(pr.p); if (pr.u.tN3) this.set(pr, { tN3: this.n3 }); return pr; }
  set(pr, vals) {
    const gl = this.gl;
    for (const k in vals) {
      const e = pr.u[k], v = vals[k]; if (!e || v === undefined) continue;
      if (e.unit >= 0) { gl.activeTexture(gl.TEXTURE0 + e.unit); gl.bindTexture(e.target, v); continue; }
      switch (e.type) {
        case gl.FLOAT: gl.uniform1f(e.l, v); break; case gl.INT: gl.uniform1i(e.l, v); break; case gl.FLOAT_VEC2: gl.uniform2fv(e.l, v); break; case gl.FLOAT_VEC3: gl.uniform3fv(e.l, v); break;
        case gl.FLOAT_VEC4: gl.uniform4fv(e.l, v); break; case gl.FLOAT_MAT3: gl.uniformMatrix3fv(e.l, false, v); break; case gl.FLOAT_MAT4: gl.uniformMatrix4fv(e.l, false, v); break;
      }
    }
  }
  make2d(w, h, f, o = {}) {
    const gl = this.gl, t = gl.createTexture(), T = o.layers ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, n = o.mips ? 1 + Math.floor(Math.log2(Math.max(w, h))) : 1; gl.bindTexture(T, t);
    if (o.layers) gl.texStorage3D(T, n, f, w, h, o.layers); else gl.texStorage2D(T, n, f, w, h);
    const q = o.near ? gl.NEAREST : gl.LINEAR, r = o.repeat ? gl.REPEAT : gl.CLAMP_TO_EDGE; gl.texParameteri(T, gl.TEXTURE_MAG_FILTER, q); gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, o.mips ? gl.LINEAR_MIPMAP_LINEAR : q); gl.texParameteri(T, gl.TEXTURE_WRAP_S, r); gl.texParameteri(T, gl.TEXTURE_WRAP_T, r);
    if (o.shadow) { gl.texParameteri(T, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE); gl.texParameteri(T, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL); }
    if (o.aniso && this.ext.aniso) gl.texParameterf(T, this.ext.aniso.TEXTURE_MAX_ANISOTROPY_EXT, 8); return t;
  }
  cube(n, mips) {
    const gl = this.gl, t = gl.createTexture(), T = gl.TEXTURE_CUBE_MAP; gl.bindTexture(T, t); gl.texStorage2D(T, mips, gl.RGBA16F, n, n);
    gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, mips > 1 ? gl.LINEAR_MIPMAP_LINEAR : gl.LINEAR); gl.texParameteri(T, gl.TEXTURE_MAG_FILTER, gl.LINEAR); return t;
  }
  solid(r, g, b, a) { const gl = this.gl, t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([r, g, b, a])); return t; }
  begin(f, w, h) { const gl = this.gl; gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.viewport(0, 0, w, h); gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.CULL_FACE); gl.disable(gl.SCISSOR_TEST); gl.depthMask(true); gl.depthFunc(gl.LEQUAL); gl.colorMask(true, true, true, true); gl.blendEquation(gl.FUNC_ADD); }          // everything another user of the context may have changed
  // a full-screen pass into one texture, or into o.fb (a finished framebuffer; null = the canvas)
  pass(name, tex, w, h, vals, o = {}) {
    const gl = this.gl, pr = this.P[name]; this.begin(o.fb !== undefined ? o.fb : this.fb, w, h);
    if (o.fb === undefined) { gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, o.face ?? gl.TEXTURE_2D, tex, o.level || 0); gl.drawBuffers([gl.COLOR_ATTACHMENT0]); }
    if (o.add) { gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE); }
    this.use(pr); this.set(pr, vals); gl.bindVertexArray(this.void); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.disable(gl.BLEND);
  }

  // ---- surroundings
  setRoom(name) {
    const gl = this.gl, r = this.levels[name] || ROOMS[name], N = 512, L = 7, X = gl.TEXTURE_CUBE_MAP_POSITIVE_X; this.roomName = name; this.R = r;
    if (!this.envRaw) { this.envRaw = this.cube(N, 10); this.env = this.cube(N / 2, L); this.irr = this.cube(16, 1); }
    if (r.level) { const [c, s] = r.light.turn; for (let f = 0; f < 6; f++) this.pass('copy', this.envRaw, N, N, { uFace: FACES[f].map((v, i, F) => i % 3 === 0 ? c * v + s * F[i + 1] : i % 3 === 1 ? c * v - s * F[i - 1] : v), tC: r.level }, { face: X + f }); gl.bindTexture(gl.TEXTURE_CUBE_MAP, this.envRaw); gl.generateMipmap(gl.TEXTURE_CUBE_MAP); }
    { const lift = .33; for (let f = 0; f < 6 && !r.level; f++) this.pass('room', this.envRaw, N, N, { uFace: FACES[f], uRoom: r.id, uLift: lift }, { face: X + f }); gl.bindTexture(gl.TEXTURE_CUBE_MAP, this.envRaw); gl.generateMipmap(gl.TEXTURE_CUBE_MAP); };
    for (let f = 0; f < 6; f++) this.pass('blur', this.irr, 16, 16, { uFace: FACES[f], tC: this.envRaw, uRough: -1, uSize: N }, { face: X + f });      // the soft panels at a third of their strength: chrome keeps its light and dark, bonnets their colour
    for (let m = 0; m < L; m++) for (let f = 0; f < 6; f++) this.pass('blur', this.env, N / 2 >> m, N / 2 >> m, { uFace: FACES[f], tC: this.envRaw, uRough: Math.max(.03, m / (L - 1)), uSize: N }, { face: X + f, level: m });
    this.lampU = null; this.shadowOf = null; if (this.car) this.lightFloor(); this.dirty = true;
  }
  // "As in the match". picture = globals/rt/textures/reflectionmaps/<level>_r.rtt of the player's disc (what the game's cars reflect), light = the text of levels/<level>.ltn (sun, sky, grading). After this setRoom(name) works as for the others.
  // Light, materials, exposure and tone curve are the game's own then (view3d.md 11). o.from = where the sun stands, as an angle round the car (0 = in front, -90 degrees = left); o.exposure
  addLevel(name, picture, light, o = {}) {
    const L = uploadLevel(this.gl, picture); let l = typeof light === 'string' ? parseLight(light) : light; const lum = q => .2126 * q[0] + .7152 * q[1] + .0722 * q[2], own = !!l;
    if (!l) { const [d, c] = L.sun, k = lum(c) || 1; l = { sun: unit([d[0], d[1], Math.max(.35, d[2])]), sunColor: c.map(q => 1.6 * (.5 + .5 * q / k)), up: L.sky.map(q => .12 + q * .4), down: L.ground.map(q => .08 + q * .5), grade: [1, 1, 1, 1] }; }          // no text: a guess from the picture
    const from = o.from ?? -1.05, turn = Math.atan2(l.sun[0], l.sun[1]) - from, c = Math.cos(turn), s = Math.sin(turn), sun = unit([c * l.sun[0] - s * l.sun[1], c * l.sun[1] + s * l.sun[0], l.sun[2]]), old = this.levels[name]; if (old) { this.gl.deleteTexture(old.level); this.gl.deleteTexture(old.raw); }
    this.levels[name] = { id: 5, floor: 5, level: L.tex, raw: L.raw, mirror: L.mirror, back: [0, 0, 0], sharp: 9, expo: 1.984 * (o.exposure || EXPOSURE[name] || 1.5), lamps: [], light: { ...l, sun, turn: [c, s], own }, info: { ...L, tex: undefined, raw: undefined } }; return this.levels[name];
  }
  // both files from the server: <base><name>.rtt and <base><name>.ltn
  async loadLevel(name, o = {}, base = '/level/') { const [p, l] = await Promise.all([fetch(base + name + '.rtt').then(r => { if (!r.ok) throw new Error('no such level: ' + name); return r.arrayBuffer(); }), fetch(base + name + '.ltn').then(r => r.ok ? r.text() : null)]); return this.addLevel(name, p, l, o); }
  // what the level's light tells the shaders
  light() { const l = this.R.light; return l ? { uSun: l.sun, uSunC: l.sunColor, uUp: l.up, uDn: l.down, uTurn: l.turn, uSunOn: this.sunlight, tShadow: this.shadow, uShadowVP: this.shadowVP } : { uTurn: [1, 0], tShadow: this.shadow || this.noShadow || (this.noShadow = this.make2d(1, 1, this.gl.DEPTH_COMPONENT24, { shadow: true })) }; }
  // the car seen from the sun
  castShadow() {
    const R = this.R, key = this.car && R.light ? [this.roomName, ...R.light.sun, this.state.join('')].join() : null; if (!key || this.shadowOf === key) return; this.shadowOf = key; const gl = this.gl, car = this.car, D = 2048, d = R.light.sun, c = car.lo.map((x, k) => (x + car.hi[k]) / 2), r = Math.hypot(...sub(car.hi, car.lo)) / 2 * 1.03;
    if (!this.shadow) { this.shadow = this.make2d(D, D, gl.DEPTH_COMPONENT24, { shadow: true }); this.shadowFb = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, this.shadowFb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, this.shadow, 0); gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE); }
    this.shadowVP = mul4(ortho(r, 0, 5 * r), look(add(c, mulS(d, 2 * r)), c, Math.abs(d[2]) > .95 ? [0, 1, 0] : [0, 0, 1])); this.begin(this.shadowFb, D, D); this.depthOnly(this.shadowVP);
  }
  // all solid parts into the depth picture that is bound, seen through VP
  depthOnly(VP) {
    const gl = this.gl, car = this.car; gl.enable(gl.DEPTH_TEST); gl.clear(gl.DEPTH_BUFFER_BIT); this.use(this.P.depth); this.set(this.P.depth, { uVP: VP }); gl.bindVertexArray(this.vao); this.runs(this.fullParts, (f, k) => gl.drawElements(gl.TRIANGLES, k, gl.UNSIGNED_INT, f * 4));
    if (this.cutParts.length) { this.use(this.P.depthcut); for (const e of this.cutParts) { const p = car.parts[e]; this.set(this.P.depthcut, { uVP: VP, tCut: this.tex[car.mats[p.mat].cut] }); gl.drawElements(gl.TRIANGLES, p.count, gl.UNSIGNED_INT, p.first * 4); } }
  }
  lamps(pr) {
    const gl = this.gl, s = this.size || 1, g = this.ground || 0, L = this.R.lamps; if (!pr.u.uLC) return; if (!L.length) { this.set(pr, { uNL: 0 }); return; }
    if (!this.lampU) { const a = (k, m, z) => Float32Array.from(L.flatMap(l => [l[k][0] * m, l[k][1] * m, l[k][2] * m + z])); this.lampU = { uLC: a('c', s, g), uLU: a('u', s, 0), uLV: a('v', s, 0), uLE: a('e', 1, 0) }; }
    this.set(pr, { uNL: L.length }); for (const k in this.lampU) gl.uniform3fv(pr.u[k].l, this.lampU[k]);
  }

  // ---- the car
  load(buf) {
    const gl = this.gl; this.free(); const car = this.car = parseCvm(buf), D = car.data; this.vao = gl.createVertexArray(); this.bufs = []; gl.bindVertexArray(this.vao);
    [[D.pos, 3, gl.FLOAT, false], [D.nrm, 4, gl.BYTE, true], [D.tan, 4, gl.BYTE, true], [D.uv, 2, gl.FLOAT, false], [D.uv1, 2, gl.FLOAT, false], [D.col, 4, gl.UNSIGNED_BYTE, true]].forEach(([a, n, t, z], i) => {
      const b = gl.createBuffer(); this.bufs.push(b); gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, a, gl.STATIC_DRAW); gl.enableVertexAttribArray(i); gl.vertexAttribPointer(i, n, t, z, 0, 0); });
    this.mainIx = gl.createBuffer(); this.bufs.push(this.mainIx); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.mainIx); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, D.index, gl.STATIC_DRAW); gl.bindVertexArray(null);
    this.tex = car.tex.map(t => uploadTexture(gl, t)); this.state = new Array(car.switches || 0).fill(0); this.refresh();
    const T = car.parts.filter(p => p.kind === 'tyre'), d = [0, 1, 2].map(k => car.hi[k] - car.lo[k]); this.ground = T.length ? Math.min(...T.map(p => p.lo[2])) : car.lo[2]; this.size = Math.max(.9, Math.min(2.4, Math.max(d[1] / 16, d[0] / 9, d[2] / 7)));
    this.lampU = null; this.shadowOf = null; this.floorHalf = 26 * this.size; this.ring = Math.hypot(d[1] / 2 + Math.abs(car.lo[1] + car.hi[1]) / 2, d[0] / 2) + 1.3 * this.size;
    this.bake(); this.lightFloor(); if (!this.outside) this.mixSheet(); this.view('three'); return car;
  }
  // gives back everything that belongs to the car on show
  free() {
    const gl = this.gl; if (!this.car) return; for (const b of this.bufs) gl.deleteBuffer(b); for (const x of this.sideIx || []) gl.deleteBuffer(x.b); for (const t of [...this.tex, this.ao, this.floorAO]) gl.deleteTexture(t);
    gl.deleteVertexArray(this.vao); this.sideIx = null; this.hover = -1; this.cursor = null; this.fly = null; this.car = null; if (this.mix) this.mix.skin = null;
  }
  // parts to be shown: no effects, the chosen state of every switch. Every lamp is there two or three times, with darker or brighter corners: 0 off, 1 on (tail lamps: low), 2 brake
  refresh() {
    const L = this.car.parts, M = this.car.mats, lamps = new Set(L.filter(p => p.kind === 'light' && p.switch).map(p => p.switch[0])), want = k => this.state[k] || (this.lightsOn && lamps.has(k) ? 1 : 0); this.lit = this.lightsOn;
    this.shown = []; L.forEach((p, i) => { if (p.kind === 'effect' || (p.switch && p.switch[1] !== want(p.switch[0]))) return; this.shown.push(i); });
    const by = (a, b) => L[a].mat - L[b].mat || a - b, cut = i => M[L[i].mat].cut !== undefined, glass = i => L[i].kind === 'glass';
    this.solidParts = this.shown.filter(i => !glass(i)).sort(by); this.cutParts = this.solidParts.filter(cut); this.fullParts = this.solidParts.filter(i => !cut(i)); this.glassParts = this.shown.filter(glass).sort(by); this.picker = null; this.dirty = true;
  }
  // how much of the surroundings every vertex and every place of the floor can see: the car's depth from n directions, added up
  bake(n = 176) {
    const gl = this.gl, car = this.car, W = 256, H = Math.ceil(car.vertices / W), t0 = performance.now(), D = 1024, FL = 512, F = this.ext.blend ? gl.RGBA32F : gl.RGBA16F;
    const depth = this.make2d(D, D, gl.DEPTH_COMPONENT24, { shadow: true }), va = this.make2d(W, H, F, { near: true }), fa = this.make2d(FL, FL, F, { near: true }); this.aoW = W; this.aoH = H;
    const fd = gl.createFramebuffer(), fv = gl.createFramebuffer(), ff = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fd); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth, 0); gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE);
    for (const [f, t] of [[fv, va], [ff, fa]]) { gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, t, 0); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT); }
    const lo = car.lo, hi = car.hi, c = lo.map((x, k) => (x + hi[k]) / 2), r = Math.hypot(...sub(hi, lo)) / 2 * 1.02;
    for (let i = 0; i < n; i++) {
      const z = 1 - (2 * i + 1) / n, s = Math.sqrt(1 - z * z), a = i * 2.399963, d = [s * Math.cos(a), s * Math.sin(a), z], VP = mul4(ortho(r, 0, 4 * r), look(add(c, mulS(d, 2 * r)), c, Math.abs(z) > .95 ? [0, 1, 0] : [0, 0, 1]));
      this.begin(fd, D, D); this.depthOnly(VP);
      this.begin(fv, W, H); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE); this.use(this.P.aov); this.set(this.P.aov, { uVP: VP, uDir: d, uAoW: W, uAoH: H, tD: depth }); gl.drawArrays(gl.POINTS, 0, car.vertices);
      if (z > 0) this.pass('aof', null, FL, FL, { uVP: VP, uDir: d, uGround: this.ground, uFloorHalf: this.floorHalf, tD: depth }, { fb: ff, add: true });
    }
    this.ao = this.make2d(W, H, gl.RGBA16F, { near: true }); this.pass('aon', this.ao, W, H, { tS: va }); this.floorAO = this.make2d(FL, FL, gl.RGBA16F); this.pass('aon', this.floorAO, FL, FL, { tS: fa });
    for (const t of [depth, va, fa]) gl.deleteTexture(t); for (const f of [fd, fv, ff]) gl.deleteFramebuffer(f); gl.finish(); this.bakeMs = performance.now() - t0; this.dirty = true;
  }
  runs(list, draw) { const L = this.car.parts; let a = -1, n = 0; for (const i of [...list].sort((x, y) => x - y)) { const p = L[i]; if (a >= 0 && p.first === a + n) n += p.count; else { if (n) draw(a, n); a = p.first; n = p.count; } } if (n) draw(a, n); }
  lightFloor() {
    const gl = this.gl, N = 512, pr = this.P.lit; if (!this.floorTex) this.floorTex = this.make2d(N, N, gl.RGBA16F, { mips: true }); this.use(pr); this.lamps(pr);
    this.pass('lit', this.floorTex, N, N, { ...this.light(), tFA: this.floorAO, tIrr: this.irr, tLevel: this.R.level || this.env, uDome: DOME, uGround: this.ground, uFloorHalf: this.floorHalf, uFloorKind: this.R.floor, uSize: this.size, uRing: this.ring }); gl.bindTexture(gl.TEXTURE_2D, this.floorTex); gl.generateMipmap(gl.TEXTURE_2D); this.dirty = true;
  }

  // ---- the paint sheet: two layers (0 = triangles whose UV map is right-handed, 1 = the mirrored ones), RGBA8: colour as the game stores it, alpha = the game's gloss
  sheetTexture(n = 2048) { if (!this.own || this.sheetN !== n) { const gl = this.gl; if (this.own) gl.deleteTexture(this.own); this.own = this.make2d(n, n, gl.RGBA8, { layers: 2, mips: true, repeat: true, aniso: true }); this.sheetN = n; } return this.sheet = this.own; }
  // the factory's mixture: k1 = car colour, k2 = skin colour (0..1 as the game stores them), skin = texture or null
  mixSheet(o = {}) {
    const gl = this.gl, c = this.car, A0 = gl.COLOR_ATTACHMENT0, A1 = gl.COLOR_ATTACHMENT1; this.mix = Object.assign(this.mix || { k1: [.48, .01, .01], k2: [1, 1, 1], skin: null }, o);
    this.outside = null; if (c.base < 0) { this.sheetOn = false; return; }
    const n = this.sheetN || 2048, t = this.sheetTexture(n); if (!this.weight) { this.weight = this.make2d(1024, 1024, gl.RGBA8, { mips: true, repeat: true }); this.small = this.make2d(1024, 1024, gl.RGBA8); }
    if (!this.trash || this.trashN !== n) { this.trash = this.make2d(n, n, gl.RGBA8); this.trashN = n; }
    const v = { tBase: this.tex[c.base], tProt: this.tex[c.protect], tSkin: this.mix.skin || this.grey, uK1: this.mix.k1, uK2: this.mix.k2, uSkinOn: this.mix.skin ? 1 : 0 };
    const go = (first, a1, s) => { gl.bindFramebuffer(gl.FRAMEBUFFER, this.fb2); first(); gl.framebufferTexture2D(gl.FRAMEBUFFER, A1, gl.TEXTURE_2D, a1, 0); gl.drawBuffers([A0, A1]); this.pass('mix', null, s, s, v, { fb: this.fb2 }); };
    for (let l = 0; l < 2; l++) go(() => gl.framebufferTextureLayer(gl.FRAMEBUFFER, A0, t, 0, l), this.trash, n);
    go(() => gl.framebufferTexture2D(gl.FRAMEBUFFER, A0, gl.TEXTURE_2D, this.small, 0), this.weight, 1024);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fb2); gl.framebufferTexture2D(gl.FRAMEBUFFER, A1, gl.TEXTURE_2D, null, 0); gl.drawBuffers([A0]);
    gl.bindTexture(gl.TEXTURE_2D, this.weight); gl.generateMipmap(gl.TEXTURE_2D); this.sheetOn = true; this.sheetDone();
  }
  sheetDone() { const gl = this.gl; gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.sheet); gl.generateMipmap(gl.TEXTURE_2D_ARRAY); this.dirty = true; }
  // the sheets of the paint engine (same GL context). color = 2 layers, sRGB numbers as they were chosen (gain 1) or as the game stores them, half as bright (gain 2, the default of mixSheet); finish = 2 layers: roughness, metal, clear coat;
  // o.film = where pearl and colour shift have their other colours: { look, film } = a sheet of the engine (engine/film.js); read at every picture
  // o.effect = its own 2-layer texture (red: .5 none, to 1 pearl, to 0 glows), without it the alpha of finish. null = back to the factory's paint
  useSheet(color, finish, o = {}) { const t = x => x && (x.t || x); if (!color) { this.outside = null; this.mixSheet(); return; } this.sheet = t(color); this.outside = { finish: t(finish) || null, effect: t(o.effect) || null, gain: o.gain || 1, film: o.film || null }; this.sheetOn = true; this.dirty = true; }

  // a picture (texture) or a round brush put on the car: o = place, z = towards the viewer, y = up, half sizes w, h (feet), deep = how far it reaches
  decal(d) {
    const gl = this.gl, pr = this.P.decal; if (!this.sideIx) this.splitSides(); const y = unit(sub(d.y, mulS(d.z, dot(d.y, d.z)))), x = cross(y, d.z);
    for (let l = 0; l < 2; l++) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fb2); gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, this.sheet, 0, l); gl.drawBuffers([gl.COLOR_ATTACHMENT0]); this.begin(this.fb2, this.sheetN, this.sheetN);
      gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE); this.use(pr);
      this.set(pr, { uO: d.o, uX: mulS(x, d.w), uY: mulS(y, d.h), uZ: d.z, uDeep: d.deep || 1.2, uRound: d.image ? 0 : d.soft ? 2 : 1, uCol: d.color || [1, 1, 1], uAlpha: d.alpha ?? 1, uHalf: 1 / (this.outside ? this.outside.gain : 2), tI: d.image || this.grey, uOff: [0, 0] });
      gl.bindVertexArray(this.vao); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.sideIx[l].b); gl.drawElements(gl.TRIANGLES, this.sideIx[l].n, gl.UNSIGNED_INT, 0); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.mainIx);
    }
    gl.disable(gl.BLEND); gl.bindVertexArray(null); if (!d.more) this.sheetDone();
  }
  splitSides() {
    const gl = this.gl, { index, tan } = this.car.data, L = [[], []];
    for (const p of this.car.parts) if (p.kind === 'paint') for (let i = p.first; i < p.first + p.count; i += 3) L[tan[index[i] * 4 + 3] > 0 ? 0 : 1].push(index[i], index[i + 1], index[i + 2]);
    gl.bindVertexArray(null); this.sideIx = L.map(a => { const b = gl.createBuffer(); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, b); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, Uint32Array.from(a), gl.STATIC_DRAW); return { b, n: a.length }; });
  }
  image(src, srgb = false) {
    const gl = this.gl, T = gl.TEXTURE_2D, t = gl.createTexture(); gl.bindTexture(T, t); gl.texImage2D(T, 0, srgb ? gl.SRGB8_ALPHA8 : gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, src); gl.generateMipmap(T);
    gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(T, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(T, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); return t;
  }

  // ---- camera and picking
  eye() { const c = this.cam, k = Math.cos(c.pitch), e = add(c.target, mulS([k * Math.sin(c.yaw), k * Math.cos(c.yaw), Math.sin(c.pitch)], c.dist)); e[2] = Math.max(e[2], this.ground + .25); return e; }
  // shift = where the middle of the camera's picture lies on the canvas (-1..1, right and up): the car stands in the free place between the panels, and nothing is squeezed by it
  matrices(w, h) { const e = this.eye(), L = persp(this.cam.fov, w / h, .5, 900); L[8] = -this.shift[0]; L[9] = -this.shift[1]; const VP = mul4(L, look(e, this.cam.target)); return { e, VP, inv: inv4(VP) }; }
  orbit(dx, dy) { const c = this.cam; this.fly = null; c.yaw += dx; c.pitch = Math.max(-.12, Math.min(1.5, c.pitch + dy)); this.dirty = true; }
  // k < 1 = nearer; with x, y (0..1 on the canvas) the place under the mouse stays where it is
  zoom(k, x, y) {
    const c = this.cam, d = Math.max(2.5, Math.min(60 * this.size, c.dist * k)); this.fly = null; k = d / c.dist;
    if (x !== undefined) { const h = this.pick(x, y), r = this.rayAt(x, y), f = unit(sub(c.target, r.o)), p = h ? h.point : add(r.o, mulS(r.d, c.dist / Math.max(.2, dot(r.d, f)))); c.target = add(p, mulS(sub(c.target, p), k)); } c.dist = d; this.dirty = true;
  }
  // distance and target that put the car into the middle of the picture, filling at most this.area (width, height; 0..1)
  fit(yaw, pitch, area = this.area) {
    const car = this.car, P = car.data.pos, { index } = car.data, k = Math.cos(pitch), n = [k * Math.sin(yaw), k * Math.cos(yaw), Math.sin(pitch)], r = unit(cross(mulS(n, -1), [0, 0, 1])), u = cross(r, mulS(n, -1)), t = Math.tan(this.cam.fov / 2), [W, H] = this.aside || [this.canvas.width, this.canvas.height], a = [t * W / H * area[0], t * area[1]];          // aside = [w, h] of a picture that is drawn aside (P.shot)
    if (!this.hull || this.hull.car !== car) { const L = []; for (const i of this.shown) { const p = car.parts[i], s = Math.max(1, Math.floor(p.count / 600)); for (let e = p.first; e < p.first + p.count; e += s) { const v = index[e] * 3; L.push([P[v], P[v + 1], P[v + 2]]); } } this.hull = { car, L }; }
    let c = car.lo.map((x, i) => (x + car.hi[i]) / 2), d = 20;
    for (let round = 0; round < 6; round++) {
      let q = [1e9, -1e9, 1e9, -1e9]; const Q = this.hull.L.map(p => { const s = sub(p, c); return [dot(s, r), dot(s, u), dot(s, n)]; }); d = 1; for (const [x, y, z] of Q) d = Math.max(d, Math.abs(x) / a[0] + z, Math.abs(y) / a[1] + z);
      for (const [x, y, z] of Q) { const w = d / (d - z); q = [Math.min(q[0], x * w), Math.max(q[1], x * w), Math.min(q[2], y * w), Math.max(q[3], y * w)]; } c = add(c, add(mulS(r, (q[0] + q[1]) / 2), mulS(u, (q[2] + q[3]) / 2)));
    }
    return { yaw, pitch, dist: d, target: c };
  }
  // a named view (VIEWS) or [turn, height]; ms = time of the flight
  view(v, ms = 0) { const [y, p] = VIEWS[v] || v; this.goTo(this.fit(y, p), ms); }
  // looks straight at a place of the car (double click on a part, a picture that was just dropped)
  face(point, normal, ms = 250, dist) { const f = this.fit(...VIEWS.three).dist; this.goTo({ yaw: Math.abs(normal[2]) > .92 ? this.cam.yaw : Math.atan2(normal[0], normal[1]), pitch: Math.max(.04, Math.min(1.35, Math.asin(Math.max(-1, Math.min(1, normal[2]))) * .9 + .06)), dist: dist || f * .55, target: point }, ms); }
  goTo(to, ms = 0) { const c = this.cam, turn = to.yaw === undefined ? 0 : ((to.yaw - c.yaw + Math.PI) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI) - Math.PI; to = { ...to, yaw: c.yaw + turn }; if (ms <= 0) { Object.assign(c, to); this.fly = null; } else this.fly = { from: { ...c, target: [...c.target] }, to, at: performance.now(), ms }; this.dirty = true; }
  // to be called before every picture; true = still flying
  tick(now = performance.now()) { const f = this.fly; if (!f) return false; let t = Math.min(1, (now - f.at) / f.ms); const k = t * t * (3 - 2 * t), m = (a, b) => a + (b - a) * k, c = this.cam; for (const n of ['yaw', 'pitch']) if (f.to[n] !== undefined) c[n] = m(f.from[n], f.to[n]); if (f.to.dist) c.dist = Math.exp(m(Math.log(f.from.dist), Math.log(f.to.dist))); if (f.to.target) c.target = f.from.target.map((x, i) => m(x, f.to.target[i])); this.dirty = true; if (t >= 1) this.fly = null; return !!this.fly; }
  pan(dx, dy) { this.fly = null; const c = this.cam, f = unit(sub(c.target, this.eye())), r = unit(cross(f, [0, 0, 1])), u = cross(r, f), k = c.dist * Math.tan(c.fov / 2) * 2; c.target = add(c.target, add(mulS(r, -dx * k), mulS(u, dy * k))); this.dirty = true; }
  rayAt(x, y) {
    const m = this.matrices(this.canvas.width, this.canvas.height), q = [x * 2 - 1, 1 - y * 2, 1], p = [0, 1, 2, 3].map(i => q[0] * m.inv[i] + q[1] * m.inv[4 + i] + q[2] * m.inv[8 + i] + m.inv[12 + i]);
    return { o: m.e, d: unit(sub([p[0] / p[3], p[1] / p[3], p[2] / p[3]], m.e)) };
  }
  // x, y = 0..1 from the top left corner of the canvas. -> { part, kind, paint, uv, side, point, normal, dist, ... } or null
  sees(o, d) { if (!this.picker) this.picker = new Picker(this.car, this.shown); return this.picker.ray(o, d); }      // the first thing along this ray (guns, glass and tyres too), or null
  pick(x, y, only) { if (!this.picker) this.picker = new Picker(this.car, this.shown); const r = this.rayAt(x, y); return this.picker.ray(r.o, r.d, only); }
  // Where a picture goes that is dropped here; size = half its width in feet. On paint: the same as pick(). On a lamp glass, a gun, a wheel or just beside the car: the nearest paint that is well SEEN around the mouse (.beside = true);
  // its surface is continued to the mouse as long as the picture still lies on the paint then.   null = no paint near (far = how far to look, as a share of the picture's height)
  place(x, y, size = .5, far = .12) {
    const real = h => { const U = this.car.data.uv, [a, b, c] = h.vertices.map(i => [U[i * 2], U[i * 2 + 1]]); return h.paint && Math.abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) > 1e-6; };          // up to 3 % of a car's paint has no area on its sheet (all corners on one line): nothing can be shown there
    const h = this.pick(x, y); if (h && real(h)) return h; const a = this.canvas.height / this.canvas.width, ray = this.rayAt(x, y); let b = null, face = .12;
    for (let r = .008; r <= far && face < .45; r *= 1.35) for (let i = 0; i < 16; i++) { const X = x + Math.cos(i * Math.PI / 8) * r * a, Y = y + Math.sin(i * Math.PI / 8) * r, q = this.pick(X, Y); if (!q || !real(q)) continue; const f = -dot(this.rayAt(X, Y).d, q.normal); if (f > face) { face = f; b = q; } }
    if (!b) return null;
    const t = dot(sub(b.point, ray.o), b.normal) / dot(ray.d, b.normal), p = add(ray.o, mulS(ray.d, t)); return { ...b, point: t > 0 && Math.hypot(...sub(p, b.point)) < size * .7 ? p : b.point, beside: true, over: h ? h.part : -1 };
  }
  // place in the car's space -> place on the canvas (0..1)
  project(p) { const m = this.matrices(this.canvas.width, this.canvas.height).VP, q = [0, 1, 3].map(i => p[0] * m[i] + p[1] * m[4 + i] + p[2] * m[8 + i] + m[12 + i]); return [q[0] / q[2] * .5 + .5, .5 - q[1] / q[2] * .5]; }

  // ---- drawing
  targets(w, h) {
    const gl = this.gl, C0 = gl.COLOR_ATTACHMENT0, DA = gl.DEPTH_ATTACHMENT, L = this.sets ||= [], k = L.findIndex(t => t.w === w && t.h === h); if (k >= 0) { this.T = L.splice(k, 1)[0]; L.push(this.T); return; }          // two sizes stay ready: the full one and the small one for moving
    if (L.length > 1) { const T = L.shift(); for (const t of T.tex) gl.deleteTexture(t); for (const f of T.fbs) gl.deleteFramebuffer(f); for (const r of T.rbs) gl.deleteRenderbuffer(r); }
    const T = this.T = { w, h, tex: [], fbs: [], rbs: [] }, tx = (a, b, o) => { const t = this.make2d(a, b, gl.RGBA16F, o); T.tex.push(t); return t; };
    const rb = (f, a, b, n) => { const r = gl.createRenderbuffer(); T.rbs.push(r); gl.bindRenderbuffer(gl.RENDERBUFFER, r); if (n) gl.renderbufferStorageMultisample(gl.RENDERBUFFER, n, f, a, b); else gl.renderbufferStorage(gl.RENDERBUFFER, f, a, b); return r; };
    const fbo = (...c) => {
      const f = gl.createFramebuffer(); T.fbs.push(f); gl.bindFramebuffer(gl.FRAMEBUFFER, f); for (const [at, r] of c) r instanceof WebGLTexture ? gl.framebufferTexture2D(gl.FRAMEBUFFER, at, gl.TEXTURE_2D, r, 0) : gl.framebufferRenderbuffer(gl.FRAMEBUFFER, at, gl.RENDERBUFFER, r);
      const s = gl.checkFramebufferStatus(gl.FRAMEBUFFER); if (s !== gl.FRAMEBUFFER_COMPLETE) throw new Error('framebuffer ' + s.toString(16)); return f;
    };
    T.color = tx(w, h); T.out = fbo([C0, T.color]); T.main = fbo([C0, rb(gl.RGBA16F, w, h, this.samples)], [DA, rb(gl.DEPTH_COMPONENT24, w, h, this.samples)]);
    T.rw = w >> 1; T.rh = h >> 1; T.mirror = tx(T.rw, T.rh, { mips: true }); T.mfb = fbo([C0, T.mirror], [DA, rb(gl.DEPTH_COMPONENT24, T.rw, T.rh, 0)]);
    T.glow = []; for (let i = 1; i < 7; i++) { const a = Math.max(2, w >> i), b = Math.max(2, h >> i); T.glow.push({ t: tx(a, b), a, b }); } L.push(T);
  }
  film() { const o = this.outside, q = o && o.film, L = q && q.look, sheet = L && L.mode === 2 && (q.film ? q.film.t || q.film : null); return { uFilm: !L ? 0 : sheet ? 2 : 1, uFilmB: L ? L.b : [0, 0, 0], uFilmC: L ? L.c : [0, 0, 0], tFilm: sheet || this.none }; }
  drawCar(list, m, mirror) {
    const gl = this.gl, car = this.car, match = this.R.light, pr = match ? this.P.carM : this.P.car, f = this.finish, out = this.outside, cur = this.cursor, ex = this.R.expo * this.expo; this.use(pr); this.lamps(pr); gl.bindVertexArray(this.vao);
    this.set(pr, { ...match && this.light(), uVP: m.VP, uEye: m.e, uMirror: mirror ? 1 : 0, uGround: this.ground, uAoW: this.aoW, uWear: this.wear, uDirt: this.dirt, uFloorHalf: this.floorHalf, uAoMix: this.aoMix, uExpo: ex, uHorizon: this.R.horizon || 0, tAO: this.ao, tLut: this.lut, tFloor: this.floorTex, tEnv: this.env, tIrr: this.irr, tRaw: this.R.raw, uMirrorK: this.R.mirror || 1,
      tWeight: out || !this.weight ? this.white || (this.white = this.solid(255, 255, 255, 255)) : this.weight, tSheet: this.sheet || this.none, tFinish: out && out.finish || this.none, tEffect: out && out.effect || this.none, uFinishOn: out && out.finish ? out.effect ? 1 : 2 : 0, ...this.film(), uGain: out ? out.gain : 2, uFactory: f.factory && !out ? 1 : 0, uGlowK: this.paintGlow,
      uBase: [f.rough, f.metal, f.coat || 0, f.effect ?? .502], uTwo: f.second && !out ? [...f.second, 1] : [0, 0, 0, 0], uOver: f.over && !out ? f.over : [0, 0, 0, 0], uCur: cur && !mirror ? [...cur.point, cur.radius] : [0, 0, 0, 0] });
    let last = -1;
    for (const i of list) {
      const p = car.parts[i], q = car.mats[p.mat], key = p.mat * 16 + KIND[p.kind], cut = q.cut !== undefined && !mirror && this.samples > 1;
      if (key !== last) {
        last = key; const t = r => q[r] === undefined ? this.grey : this.tex[q[r]], flat = q.normal === undefined || car.tex[q.normal].w <= 8, s = q.spec, g = p.kind === 'light' && q.glow || [0, 0, 0];
        cut ? gl.enable(gl.SAMPLE_ALPHA_TO_COVERAGE) : gl.disable(gl.SAMPLE_ALPHA_TO_COVERAGE);
        this.set(pr, { uKind: KIND[p.kind], uSheetOn: this.sheetOn && q.sheet ? 1 : 0, tColor: p.kind === 'glass' && q.sheet && car.base >= 0 ? this.tex[car.base] : t('color'), tNormal: t('normal'), tScratch: t('scratch'), tMask: t('mask'), tCut: t('cut'), uWearM: q.wear, uShade: q.shade,
          uHas: (q.color !== undefined ? 1 : 0) | (flat ? 0 : 2) | (q.scratch !== undefined ? 4 : 0) | (q.mask !== undefined ? 8 : 0) | (q.cut !== undefined ? 16 : 0) | (q.matt ? 32 : 0), uSpec: [s[0] || 30, s[1] || .1, s[2] || 0, q.alpha ?? -1], uEdge: q.wear === 1 ? [s[3] || 4, s[4]] : [4, 0], uNum: s.slice(0, 4), uLamp: s[4], uTint2: q.tint2 || [1, 1, 1],
          uTint: p.kind === 'rim' ? this.rimColor : p.kind === 'glass' && q.glow || q.tint || [1, 1, 1],
          uGlow: g.map(x => x * (q.power || (this.lightsOn ? Math.max(1, 8 / Math.max(...g, .01)) : 0))) });
      }
      this.set(pr, { uHover: i === this.hover ? 1 : 0 }); gl.drawElements(gl.TRIANGLES, p.count, gl.UNSIGNED_INT, p.first * 4);
    }
    gl.disable(gl.SAMPLE_ALPHA_TO_COVERAGE);
  }
  // For the page: call it at every requestAnimationFrame. It draws only when something changed (true = it did). While things move, a slow graphics unit draws a smaller picture (down to half as wide), and the full one as soon as it stands still.
  // budget = milliseconds of the graphics unit for one picture while moving; measured with its own clock where the browser offers it, else by the distance of the pictures
  frame(now = performance.now(), budget = 11) {
    if (!this.car) return false; const gl = this.gl, q = this.pace ||= { s: 1, last: 0, full: 0, wait: null, gaps: [], X: gl.getExtension('EXT_disjoint_timer_query_webgl2') }, cost = s => .12 + .88 * s * s;
    if (q.wait && gl.getQueryParameter(q.wait.o, gl.QUERY_RESULT_AVAILABLE)) { const ms = gl.getQueryParameter(q.wait.o, gl.QUERY_RESULT) / 1e6, f = ms / cost(q.wait.s); if (!gl.getParameter(q.X.GPU_DISJOINT_EXT) && ms > 0) { q.full = q.full ? q.full + (f - q.full) * .3 : f; q.want = Math.sqrt(Math.max(0, (budget / q.full - .12) / .88)); } gl.deleteQuery(q.wait.o); q.wait = null; }
    if (this.dirty || this.fly) {
      const gap = now - q.last; q.last = now; if (!q.X && gap < 200) { q.gaps.push(gap); if (q.gaps.length > 7) { const g = q.gaps.sort((a, b) => a - b)[4]; q.gaps = []; if (g > 26) q.want = q.s * .8; } }
      if (q.want !== undefined && (q.want < q.s * .97 || q.want > q.s * 1.15 || q.want >= 1 && q.s < 1)) q.s = q.want > .93 ? 1 : Math.max(.5, Math.round(q.want * 16) / 16);          // steps of 1/16, so that it does not swing
      const o = q.X && !q.wait ? gl.createQuery() : null; if (o) gl.beginQuery(q.X.TIME_ELAPSED_EXT, o); this.render({ scale: q.s }); if (o) { gl.endQuery(q.X.TIME_ELAPSED_EXT); q.wait = { o, s: q.s }; } q.small = q.s < 1; return true;
    }
    if (q.small && now - q.last > 120) { q.small = false; this.render(); return true; }
    return false;
  }
  render(o = {}) {
    this.tick(); if (this.lit !== this.lightsOn) this.refresh(); this.castShadow(); const gl = this.gl, W = o.w || this.canvas.width, H = o.h || this.canvas.height, k = o.scale || 1, w = Math.max(16, Math.round(W * k)), h = Math.max(16, Math.round(H * k)); this.targets(w, h);
    const T = this.T, m = this.matrices(W, H), R = this.R, ex = R.expo * this.expo, both = gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT; gl.clearColor(0, 0, 0, 0);
    // the car upside down, for the shine of the floor
    this.begin(T.mfb, T.rw, T.rh); gl.enable(gl.DEPTH_TEST); gl.clear(both);
    if (R.floor !== 2) { gl.enable(gl.CULL_FACE); gl.cullFace(gl.FRONT); this.drawCar(this.solidParts, m, true); this.drawCar(this.glassParts, m, true); }
    gl.bindTexture(gl.TEXTURE_2D, T.mirror); gl.generateMipmap(gl.TEXTURE_2D);
    // the picture: solid parts, floor, background, glass
    this.begin(T.main, w, h); gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LEQUAL); gl.clear(both); gl.enable(gl.CULL_FACE); gl.cullFace(gl.BACK); this.drawCar(this.solidParts, m, false); gl.disable(gl.CULL_FACE);
    let pr = this.P.floor; this.use(pr); this.lamps(pr); gl.bindVertexArray(this.void);
    this.set(pr, { ...this.light(), uVP: m.VP, uEye: m.e, uBack: R.back, uGround: this.ground, uFloorHalf: this.floorHalf, uExpo: ex, uView: [w, h], tFloor: this.floorTex, tFA: this.floorAO, tRefl: T.mirror, tLut: this.lut, tEnv: this.env, tIrr: this.irr, tLevel: R.level || this.env, uDome: DOME, uFar: FAR, uFloorKind: R.floor, uSize: this.size, uRing: this.ring, uLo: this.car.lo, uHi: this.car.hi }); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    pr = this.P.back; this.use(pr); this.set(pr, { ...this.light(), uInv: m.inv, uEye: m.e, uBack: R.back, uExpo: ex, uBackSharp: R.sharp, uDome: DOME, uFar: FAR, tEnv: R.level || this.env, uSize: this.size, uGround: this.ground }); gl.depthMask(false); gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.ONE, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); gl.enable(gl.CULL_FACE); for (const s of R.light ? [gl.BACK] : [gl.FRONT, gl.BACK]) { gl.cullFace(s); this.drawCar(this.glassParts, m, false); }          // the game draws only the side of a pane that faces the camera
    gl.depthMask(true); gl.disable(gl.BLEND); gl.disable(gl.CULL_FACE); gl.bindFramebuffer(gl.READ_FRAMEBUFFER, T.main); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, T.out); gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    // glow, curve, screen
    const g = !!R.light, G = g ? T.glow.slice(0, w > 1800 ? 5 : 4) : T.glow; G.forEach((q, i) => this.pass('down', q.t, q.a, q.b, { tS: i ? G[i - 1].t : T.color, uFirst: i ? 0 : g ? 2 : 1 })); for (let i = G.length - 1; i > 0; i--) this.pass('up', G[i - 1].t, G[i - 1].a, G[i - 1].b, { tS: G[i].t, uK: g ? 1 : .85 }, { add: true });
    this.pass('post', null, W, H, { tS: T.color, tG: G[0].t, uGlow: g ? .5 * 4 / G.length : this.glow * .10, uVig: g ? .45 : .55, uGame: g ? 1 : 0, uGrade: g ? R.light.grade : [1, 1, 1, 1] }, { fb: null }); this.dirty = false;
  }
}
