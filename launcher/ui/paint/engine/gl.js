// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Small WebGL2 layer of the paint engine. No third-party code.
export function context(canvas, o = {}) {
  const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, depth: true, preserveDrawingBuffer: true, powerPreference: 'high-performance', ...o });
  if (!gl) throw new Error('WebGL2 is not available');
  gl.getExtension('EXT_color_buffer_float'); gl.getExtension('OES_texture_float_linear'); gl.getExtension('EXT_float_blend');
  gl.x = { aniso: gl.getExtension('EXT_texture_filter_anisotropic'), s3tc: gl.getExtension('WEBGL_compressed_texture_s3tc'), srgb: gl.getExtension('WEBGL_compressed_texture_s3tc_srgb'),
    bptc: gl.getExtension('EXT_texture_compression_bptc'), timer: gl.getExtension('EXT_disjoint_timer_query_webgl2'), par: gl.getExtension('KHR_parallel_shader_compile') };
  gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); gl.pixelStorei(gl.PACK_ALIGNMENT, 1);
  gl.empty = gl.createVertexArray();
  return gl;
}
// The context itself notes everything that is made with it; the function it gives back takes all of it from the card and lets the context go. (Losing the context alone leaves twice as much behind in the browser's own process: measured, frame's notes)
export function noted(gl) { const all = new Map(); for (const K of ['Texture', 'Buffer', 'Framebuffer', 'Renderbuffer', 'VertexArray', 'Query', 'Sampler', 'Program', 'Shader']) { const make = gl['create' + K].bind(gl), away = gl['delete' + K].bind(gl); gl['create' + K] = (...a) => { const x = make(...a); if (x) all.set(x, away); return x; }; gl['delete' + K] = x => { all.delete(x); away(x); }; }
  return () => { for (const [x, away] of all) away(x); all.clear(); const c = gl.canvas, x = gl.getExtension('WEBGL_lose_context'); gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.useProgram(null); c.width = c.height = 1; gl.clear(gl.COLOR_BUFFER_BIT); gl.finish(); if (x) x.loseContext(); }; }
// The same context for one user who goes as a whole (the engine of one car): it notes what he makes, freeAll() takes all of it from the card. Programs are not noted: they go on to the next one
export function track(gl) { const g = { freeAll() { for (const [x, away] of all) away(x); all.clear(); } }, all = new Map(); for (let o = gl; o && o !== Object.prototype; o = Object.getPrototypeOf(o)) for (const k of Object.getOwnPropertyNames(o)) { if (k in g || k === 'constructor') continue; const d = Object.getOwnPropertyDescriptor(o, k); if (typeof d.value === 'function') g[k] = d.value.bind(gl); else if ('value' in d) g[k] = d.value; else Object.defineProperty(g, k, { get: () => gl[k], enumerable: true }); }
  for (const K of ['Texture', 'Buffer', 'Framebuffer', 'Renderbuffer', 'VertexArray', 'Query', 'Sampler']) { const make = gl['create' + K].bind(gl), away = gl['delete' + K].bind(gl); g['create' + K] = () => { const x = make(); if (x) all.set(x, away); return x; }; g['delete' + K] = x => { all.delete(x); away(x); }; } g.noted = all; return g; }
const HEAD = '#version 300 es\nprecision highp float;precision highp int;precision highp sampler2D;precision highp sampler2DArray;precision highp usampler2D;precision highp samplerCube;precision highp sampler2DShadow;precision highp sampler3D;precision highp usampler2DArray;\n';
export const FULL = 'out vec2 vUv;void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);vUv=p;gl_Position=vec4(p*2.-1.,0.,1.);}';
// start a program without waiting for it (the browser compiles on other threads); program(..., started) picks it up
const ATTR = ['aPos', 'aNrm', 'aUv', 'aPart', 'aExtra', 'aBake'];
export function start(gl, vs, fs) { const p = gl.createProgram(), sh = [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]].map(([t, s]) => { const h = gl.createShader(t); gl.shaderSource(h, HEAD + s); gl.compileShader(h); gl.attachShader(p, h); return h; }); ATTR.forEach((a, i) => gl.bindAttribLocation(p, i, a)); gl.linkProgram(p); return { p, sh }; }
export const started = (gl, q) => !gl.x.par || gl.getProgramParameter(q.p, gl.x.par.COMPLETION_STATUS_KHR);
export function program(gl, vs, fs, name = '', q = null) {
  if (q && gl.getProgramParameter(q.p, gl.LINK_STATUS)) return table(gl, q.p, name);
  const p = gl.createProgram();
  for (const [t, s] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
    const h = gl.createShader(t), src = HEAD + s; gl.shaderSource(h, src); gl.compileShader(h); gl.attachShader(p, h);
    if (!gl.getShaderParameter(h, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(h), m = /0:(\d+)/.exec(log || ''), l = src.split('\n'), n = m ? +m[1] : 1;
      throw new Error(name + ' shader: ' + log + '\n' + l.slice(Math.max(0, n - 4), n + 2).map((x, i) => (Math.max(0, n - 4) + i + 1) + ': ' + x).join('\n'));
    }
  }
  ATTR.forEach((a, i) => gl.bindAttribLocation(p, i, a));
  gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(name + ' link: ' + gl.getProgramInfoLog(p));
  return table(gl, p, name);
}
function table(gl, p, name) {
  const u = {}, types = {}; let unit = 0; const units = {};
  for (let i = 0, n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i < n; i++) {
    const a = gl.getActiveUniform(p, i), k = a.name.replace(/\[0\]$/, ''); u[k] = gl.getUniformLocation(p, a.name); types[k] = a;
  }
  gl.useProgram(p);
  for (const k in types) { const t = types[k].type; if ([gl.SAMPLER_2D, gl.SAMPLER_2D_ARRAY, gl.SAMPLER_CUBE, gl.UNSIGNED_INT_SAMPLER_2D, gl.INT_SAMPLER_2D, gl.SAMPLER_2D_SHADOW, gl.UNSIGNED_INT_SAMPLER_2D_ARRAY, gl.SAMPLER_3D].includes(t)) { units[k] = unit; gl.uniform1i(u[k], unit++); } }
  return { p, u, types, units, name };
}
// set uniforms by name: numbers, arrays, textures ({t, target}) ; unknown names are ignored (the shader does not use them)
export function use(gl, pr, vals) {
  gl.useProgram(pr.p);
  for (const k in vals) {
    const l = pr.u[k]; if (l === undefined) continue; const v = vals[k], a = pr.types[k];
    if (k in pr.units) { gl.activeTexture(gl.TEXTURE0 + pr.units[k]); gl.bindTexture(v.target || gl.TEXTURE_2D, v.t || v); continue; }
    switch (a.type) {
      case gl.FLOAT: a.size > 1 ? gl.uniform1fv(l, v) : gl.uniform1f(l, v); break;
      case gl.FLOAT_VEC2: gl.uniform2fv(l, v); break; case gl.FLOAT_VEC3: gl.uniform3fv(l, v); break; case gl.FLOAT_VEC4: gl.uniform4fv(l, v); break;
      case gl.INT: case gl.BOOL: a.size > 1 ? gl.uniform1iv(l, v) : gl.uniform1i(l, v); break; case gl.INT_VEC2: gl.uniform2iv(l, v); break; case gl.INT_VEC4: gl.uniform4iv(l, v); break;
      case gl.UNSIGNED_INT: gl.uniform1ui(l, v); break;
      case gl.FLOAT_MAT3: gl.uniformMatrix3fv(l, false, v); break; case gl.FLOAT_MAT4: gl.uniformMatrix4fv(l, false, v); break;
      default: throw new Error('uniform type ' + a.type + ' of ' + k);
    }
  }
}
export function tex(gl, w, h, ifmt, o = {}) {
  const target = o.layers ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, t = gl.createTexture(); gl.bindTexture(target, t);
  const levels = o.mips ? (o.mips === true ? 1 + Math.floor(Math.log2(Math.max(w, h))) : o.mips) : 1;
  if (o.layers) gl.texStorage3D(target, levels, ifmt, w, h, o.layers); else gl.texStorage2D(target, levels, ifmt, w, h);
  const f = o.filter || gl.LINEAR; gl.texParameteri(target, gl.TEXTURE_MAG_FILTER, f); gl.texParameteri(target, gl.TEXTURE_MIN_FILTER, o.mips ? gl.LINEAR_MIPMAP_LINEAR : f);
  const wr = o.wrap || gl.CLAMP_TO_EDGE; gl.texParameteri(target, gl.TEXTURE_WRAP_S, wr); gl.texParameteri(target, gl.TEXTURE_WRAP_T, wr);
  if (o.aniso && gl.x.aniso) gl.texParameterf(target, gl.x.aniso.TEXTURE_MAX_ANISOTROPY_EXT, o.aniso);
  return { t, target, w, h, ifmt, levels, layers: o.layers || 0 };
}
export function dropTex(gl, t) { if (t) gl.deleteTexture(t.t); }
export function fbo(gl, list, o = {}) {      // list of tex or {tex, layer, level}
  const f = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, f); const bufs = []; let w = 0, h = 0;
  list.forEach((x, i) => { const a = x.tex || x, lv = x.level || 0; w = Math.max(1, a.w >> lv); h = Math.max(1, a.h >> lv);
    if (a.layers) gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + i, a.t, lv, x.layer || 0); else gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + i, gl.TEXTURE_2D, a.t, lv);
    bufs.push(gl.COLOR_ATTACHMENT0 + i); });
  if (o.depth) { if (o.depth.t) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, o.depth.t, 0); else { const r = gl.createRenderbuffer(); gl.bindRenderbuffer(gl.RENDERBUFFER, r);
    if (o.samples) gl.renderbufferStorageMultisample(gl.RENDERBUFFER, o.samples, gl.DEPTH_COMPONENT24, w, h); else gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, w || o.depth.w, h || o.depth.h);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, r); } }
  if (bufs.length) gl.drawBuffers(bufs); else { gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE); w = o.w || (o.depth && o.depth.w); h = o.h || (o.depth && o.depth.h); }
  const s = gl.checkFramebufferStatus(gl.FRAMEBUFFER); if (s !== gl.FRAMEBUFFER_COMPLETE) throw new Error('framebuffer 0x' + s.toString(16));
  return { f, w, h };
}
export function target(gl, f) { gl.bindFramebuffer(gl.FRAMEBUFFER, f ? f.f : null); if (f) gl.viewport(f.x || 0, f.y || 0, f.w, f.h); else gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight); }
export function full(gl) { gl.bindVertexArray(gl.empty); gl.drawArrays(gl.TRIANGLES, 0, 3); }
export function finish(gl) { const b = new Uint8Array(4); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, b); }
export class Timer {                      // GPU time of a stretch of work, read back later
  constructor(gl) { this.gl = gl; this.q = []; }
  async run(name, fn) { const gl = this.gl, x = gl.x.timer, t0 = performance.now(); if (!x) { fn(); return { name, cpu: performance.now() - t0, gpu: NaN }; }
    const q = gl.createQuery(); gl.beginQuery(x.TIME_ELAPSED_EXT, q); fn(); gl.endQuery(x.TIME_ELAPSED_EXT); const cpu = performance.now() - t0; gl.flush();
    for (let i = 0; i < 4000 && !gl.getQueryParameter(q, gl.QUERY_RESULT_AVAILABLE); i++) await new Promise(r => setTimeout(r, 1));
    const ns = gl.getQueryParameter(q, gl.QUERY_RESULT); gl.deleteQuery(q); return { name, cpu, gpu: ns / 1e6 }; }
}
// 4x4 column-major helpers
export const M = {
  ident: () => new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]),
  mul(a, b) { const o = new Float32Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; } return o; },
  persp(fy, asp, n, f) { const t = 1 / Math.tan(fy / 2); return new Float32Array([t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0]); },
  look(e, c, up) { const z = V.norm(V.sub(e, c)), x = V.norm(V.cross(up, z)), y = V.cross(z, x); return new Float32Array([x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, -V.dot(x, e), -V.dot(y, e), -V.dot(z, e), 1]); },
  inv(m) { const a = Array.from(m), o = Array.from(M.ident()); for (let i = 0; i < 4; i++) { let p = i; for (let r = i + 1; r < 4; r++) if (Math.abs(a[i * 4 + r]) > Math.abs(a[i * 4 + p])) p = r;
      if (p !== i) for (let c = 0; c < 4; c++) { [a[c * 4 + i], a[c * 4 + p]] = [a[c * 4 + p], a[c * 4 + i]];[o[c * 4 + i], o[c * 4 + p]] = [o[c * 4 + p], o[c * 4 + i]]; }
      const d = 1 / a[i * 4 + i]; for (let c = 0; c < 4; c++) { a[c * 4 + i] *= d; o[c * 4 + i] *= d; }
      for (let r = 0; r < 4; r++) if (r !== i) { const f = a[i * 4 + r]; for (let c = 0; c < 4; c++) { a[c * 4 + r] -= f * a[c * 4 + i]; o[c * 4 + r] -= f * o[c * 4 + i]; } } } return new Float32Array(o); },
  pt(m, p) { const w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15]; return [0, 1, 2].map(r => (m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]) / w); },
};
export const V = {
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], mul: (a, s) => [a[0] * s, a[1] * s, a[2] * s],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  len: a => Math.hypot(a[0], a[1], a[2]), norm: a => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
};
