// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// rsx_evil_relief.hlsl: relief, grain and highlight inside the title's own programs for solid things (rsx_evil_relief.h). tools/evil_bench/hlsl2h.py makes rsx_evil_relief_hlsl.h of it.
// Stands before the program's main; rsx_evil_relief_form.h writes the calls into the program. Feet, from the eye. t = depth below the surface's own plane along the line of sight, in feet.
// rl[0..2].xyz: place = w * (x * [0] + y * [1] + [2])   rl[3]: towards the sun, 1 = there is one   rl[4]: the eye, 1 = a body with bones
// rl[8..10]: the thing's own axes, w = the eye along them, in feet: where the grain lies
// rl[0].w: how much the sky light leans   rl[1].w: stains   rl[2].w: how much more shines against the sun
// rl[5]: depth, how far (ft), shadow of the relief, dark in the hollows   rl[6]: slope of the normal map near, far, of the grain, colour of the grain   rl[7]: how far the grain goes, sheen, uneven gloss, what to show
static float2 rl_sg = 0; static float4 rl_dbg = 0; static float rl_am = 0, rl_hd = 0; static float rl_sh = 1, rl_cv = 0, rl_nk = 1, rl_d = 0, rl_t = 0;
static float3 rl_p = 0, rl_v = 0, rl_ng = 0, rl_px = 0, rl_py = 0, rl_off = 0, rl_gi = 0;
#if RL_N
static float2 rl_u[RL_N], rl_s[RL_N], rl_jx[RL_N], rl_jy[RL_N]; static float rl_a[RL_N], rl_l[RL_N], rl_st = 0;
#endif
float2 rl_ab(float3 D) { const float2 q = float2(dot(D, rl_px), dot(D, rl_py)); return float2(rl_gi.x * q.x + rl_gi.y * q.y, rl_gi.y * q.x + rl_gi.z * q.y); }      // a step in the surface's plane -> steps of a pixel
void rl_begin(float4 sp)
{
    rl_p = sp.w * (sp.x * rl[0].xyz + sp.y * rl[1].xyz + rl[2].xyz); rl_d = length(rl_p); rl_v = -rl_p / max(rl_d, 1e-3);
    rl_px = ddx(rl_p); rl_py = ddy(rl_p);
    float3 n = cross(rl_px, rl_py); const float nn = max(dot(n, n), 1e-30); n *= rsqrt(nn); rl_ng = dot(n, rl_v) < 0 ? -n : n;
    rl_gi = float3(dot(rl_py, rl_py), -dot(rl_px, rl_py), dot(rl_px, rl_px)) / nn;       // nn = e * g - f * f, but exact where a surface is seen from its edge
}
#if RL_N
void rl_layer(int k, Texture2D T, float2 uv, float w)
{
    float tw, th, tm; T.GetDimensions(0, tw, th, tm);
    const float2 dx = ddx(uv), dy = ddy(uv); rl_u[k] = uv; rl_jx[k] = dx; rl_jy[k] = dy;
    const float a = T.Load(int3(0, 0, max((int)tm - 1, 0))).x;                                          // the smallest level says how high the relief is: sqrt(texels / 32)
    if (k == 0) rl_dbg = float4(0, T.Load(int3(frac(uv) * float2(tw, th), 0)).x, tw / 512, tm / 10);
    const float3 e1 = normalize(rl_px), e2 = cross(rl_ng, e1); const float2 q1 = rl_ab(e1), q2 = rl_ab(e2), j1 = dx * q1.x + dy * q1.y, j2 = dx * q2.x + dy * q2.y;
    const float ft = rsqrt(max(abs(j1.x * j2.y - j1.y * j2.x) * tw * th, 1e-9));                         // feet a texel
    const float2 g1 = j1 * float2(tw, th), g2 = j2 * float2(tw, th); const float q = 2 * abs(g1.x * g2.y - g1.y * g2.x) / max(dot(g1, g1) + dot(g2, g2), 1e-9); if (k == 0) rl_dbg.x = q;
    w *= smoothstep(0.2, 0.45, q);                                                                          // drawn out more than 1 : 5: the narrow side of a thing with a line of a picture on it. No relief there, and beside the line lies something else
    const float cap = 0.12; rl_a[k] = cap * (1 - exp(-a * a * 32 * ft / cap)) * w; rl_st += saturate(a * a * 20) * w;      // never deeper than 4 cm; rl_st: how steep it is, worn paint is not a canyon
    const float2 s = float2(tw, th); const float lx = dot(dx * s, dx * s), ly = dot(dy * s, dy * s);
    rl_l[k] = max(0, 0.25 * log2(max(lx, ly)) + 0.25 * log2(max(min(lx, ly), 1e-6)));                      // between the long and the short side of a pixel
}
void rl_sides(float3 T, float3 B) { const float2 t = rl_ab(normalize(T)), b = rl_ab(normalize(B)); rl_sg = float2(normalize(rl_jx[0] * t.x + rl_jy[0] * t.y).x, normalize(rl_jx[0] * b.x + rl_jy[0] * b.y).y); }
float rl_hf(float t);
void rl_dir(float3 D);
void rl_shift(float t);
void rl_lod(float by);
// How deep the line of sight goes in, its shadow towards the sun, and whether the place lies high or low
void rl_march(float a)
{
    const float vn = max(dot(rl_v, rl_ng), 0.16); const float3 st = -(rl_v - rl_ng * dot(rl_v, rl_ng)) / vn; rl_dir(st);
    float most = 0; [unroll] for (int k = 0; k < RL_N; k++) most = max(most, dot(rl_s[k], rl_s[k])); most = sqrt(most) * a;
    const float near = saturate((rl[5].y - rl_d) / (rl[5].y * 0.35)) * smoothstep(0.04, 0.22, dot(rl_v, rl_ng)) * min(1, 0.025 / max(most, 1e-5)); a *= near;       // never further than 2.5 % of the picture: beside a wall there stands something else on it
    rl_t = 0;
    [branch] if (a > 0.0015 && near > 0) {
        const float n = ceil(lerp(24, 9, saturate(vn * 1.4))), dt = 2 * a / n;
        float t = -a, d0 = 1e-4, d1 = 0;
        [loop] for (float i = 0; i < n; i++) { t += dt; d1 = -t - rl_hf(t) * near; if (d1 <= 0) break; d0 = d1; }
        t -= dt * saturate(-d1 / max(d0 - d1, 1e-6)); d1 = -t - rl_hf(t) * near; t += clamp(d1, -dt, dt) * 0.5;
        rl_t = clamp(t, -a, a); { const float2 px = rl_ab(st * rl_t); rl_t *= min(1, 48 * rsqrt(max(dot(px, px), 1))); } rl_off = st * rl_t; rl_shift(rl_t);
        const float ln = dot(rl[3].xyz, rl_ng);
        [branch] if (rl[3].w > 0 && ln > 0.02) {
            const float3 sl = (rl[3].xyz - rl_ng * ln) / max(ln, 0.12); rl_dir(sl);
            const float y0 = rl_hf(0) * near, top = a - y0, dr = top / 9; float o = 0;
            [loop] for (float i = 0.6; i < 9; i++) { const float r = i * dr; o = max(o, (rl_hf(r) * near - (y0 + r)) / (0.10 * a + 0.35 * r)); }
            rl_sh = 1 - saturate(o * 1.6) * rl[5].z * near * (1 - 0.35 * saturate(rl_st));
        }
    }
}
void rl_hollow(float a) { rl_dir(0); const float h = rl_hf(0); rl_am = a; rl_hd = h / max(a, 1e-5) * 0.5 + 0.5; rl_lod(3.5); rl_cv = clamp((h - rl_hf(0)) / max(a, 1e-5), -1, 1) * saturate(rl_st) * (1 - 0.45 * saturate(rl_st)); rl_lod(-3.5); }
#endif
float rl_k(float2 s) { return 1 + (rl_nk - 1) / (1 + 30 * dot(s, s)); }       // what is flat gets more, what is steep already stays
float4 rl_n(float4 n) { const float k = rl_k(n.yw); return float4(n.x, n.y * k, n.z, n.w * k); }
float4 rl_r(float4 n) { const float k = rl_k(n.yw * 2 - 1); return float4(n.x, (n.y - 0.5) * k + 0.5, n.z, (n.w - 0.5) * k + 0.5); }      // the same before * 2 - 1
#if RL_GRAIN
float4 rl_mix(Texture2D T, SamplerState S, float2 uv, float2 dx, float2 dy, float k1, float k2)
{
    const float2x2 m = float2x2(0.829, 0.559, -0.559, 0.829); const float2 u2 = mul(m, uv) * 0.23 + 0.37, x2 = mul(m, dx) * 0.23, y2 = mul(m, dy) * 0.23;
    const float4 a = T.SampleGrad(S, uv, dx, dy) - 0.5, b = T.SampleGrad(S, u2, x2, y2) - 0.5;
    return float4(a.xy * k1 + mul(b.xy, m) * k2, a.zw * k1 + b.zw * k2) * 2;
}
#endif
// Everything is worked out: b = 2 * albedo, c = 2 * highlight colour and log2(exponent) / 10, d = normal and the sun's shadow
void rl_end(inout float4 a, inout float4 b, inout float4 c, inout float4 d)
{
    float3 n = normalize(_rsx_lin2srgb(d).xyz * 2 - 1); const float solid = 1 - rl[4].w;                                   // people are left alone
    const float k = 1 + rl[5].w * (rl_cv < 0 ? rl_cv : 0.7 * rl_cv) * (1 - 0.6 * rl[4].w);
    const float stone = (1 - smoothstep(0.3, 0.6, c.a)) * solid;                                                          // stone, earth, wood; not paint, glass, bare metal
#if RL_GRAIN
    const float g = saturate(2 - 2 * rl_d / rl[7].x) * solid, far = saturate(2 - rl_d / 220) * solid;
    [branch] if (far > 0) {
        float3 U, V; float2 uv, dx, dy, lie = float2(0.05, 0.0115); const float3x3 M = float3x3(rl[8].xyz, rl[9].xyz, rl[10].xyz);
        const float3 q = mul(M, rl_p + rl_off) + float3(rl[8].w, rl[9].w, rl[10].w), an = abs(mul(M, rl_ng)), qx = mul(M, rl_px), qy = mul(M, rl_py);
        if (an.z >= max(an.x, an.y)) { U = M[0]; V = M[1]; uv = q.xy; dx = qx.xy; dy = qy.xy; lie = 0.0171; }
        else if (an.x > an.y) { U = M[1]; V = M[2]; uv = q.yz; dx = qx.yz; dy = qy.yz; }
        else { U = M[0]; V = M[2]; uv = q.xz; dx = qx.xz; dy = qy.xz; }
        const float lx = dot(dx * lie, dx * lie), ly = dot(dy * lie, dy * lie);
        float wear = (RL_DT0.SampleLevel(RL_DS0, uv * lie + 0.3, 9 + 0.25 * log2(max(lx * ly, 1e-18))).w - 0.5) * 2 * far;      // stains of many feet, on walls they have run down: seen from afar, and no picture looks the same twice
#if RL_N
        wear *= 1 - 0.6 * saturate(rl_st);                                                                     // grass and broken earth have their own; a spot on them would be the shadow of nothing
#endif
        float4 s = 0; [branch] if (g > 0) s = rl_mix(RL_DT0, RL_DS0, uv * 0.3, dx * 0.3, dy * 0.3, g, g * 0.7);
        wear *= lerp(0.4, 1, smoothstep(0.05, 0.3, dot(rl_v, rl_ng)));                                         // far off on the road they lie flat like shadows of nothing
        float tone = wear * rl[1].w * (1 + 0.8 * s.w); if (tone < 0) tone = 0.65 * (exp(tone / 0.65) - 1);      // worn and dirty, never black
        const float gm = lerp(0.22, 1, stone);      // on metal dust and dents, no stones
        n = normalize(n - (U * s.x + V * s.y) * rl[6].z * gm);
        b.rgb *= max(0.2, 1 + (s.z * gm * 0.6 + tone + 0.10 * far) * rl[6].w);      // + .1: dark spots take more from the eye than light ones give
        c.rgb *= 1 + clamp((s.z - wear) * rl[7].z, -0.4, 0.8);
        const float damp = saturate(0.5 + s.w * 0.6 + wear * 0.9 + 0.3 * rl_cv) * stone * rl[7].y * saturate(1.5 - 9 * max(c.r, max(c.g, c.b)));      // what was dull gets a grain that glints where light comes low; what has a sheen of its own keeps it as broad as it is
        c.rgb = max(c.rgb, 0.09 * damp); c.a = max(saturate(c.a + s.w * rl[7].z * 0.1), 0.42 * saturate(damp * 2));
    }
#endif
    // The title's sky light knows up and down only: in the shade and at night every relief would lie flat. It is brighter from where the sun or the moon stands, darker in between.
    const float3 sky = normalize(float3(rl[3].xy * 1.2, 0.35)); const float lean = dot(n, sky) - dot(rl_ng, sky);
    b.rgb *= k * (1 + rl[0].w * lean / (1 + 2.5 * abs(lean))); c.rgb *= k * k;
    if (rl[3].w > 0) { const float3 hv = normalize(rl[3].xyz + rl_v); c.rgb = saturate(c.rgb * (1 + rl[2].w * pow(1 - saturate(dot(hv, rl_v)), 4) * solid)); }      // Fresnel: against the sun everything shines
    d.rgb = _rsx_srgb2lin(float4(n * 0.5 + 0.5, 1)).rgb; d.a *= rl_sh;
    if (rl[7].w > 0) {
        const float w = rl[7].w; float3 o = w < 1.5 ? (rl_cv * 0.5 + 0.5).xxx : w < 2.5 ? rl_sh.xxx : w < 3.5 ? frac(mul(float3x3(rl[8].xyz, rl[9].xyz, rl[10].xyz), rl_p) + float3(rl[8].w, rl[9].w, rl[10].w)) : w < 4.5 ? saturate(rl_t * 5 + 0.5).xxx : w < 5.5 ? float3(rl_sg * 0.5 + 0.5, 0) : w < 6.5 ? float3(RL_N ? 0 : 1, rl[4].w, saturate(rl_am * 5)) : w < 7.5 ? rl_hd.xxx : w < 8.5 ? c.rgb : w < 9.5 ? c.aaa : w < 10.5 ? n * 0.5 + 0.5 : w < 11.5 ? rl_dbg.xxx : w < 12.5 ? rl_dbg.yyy : w < 13.5 ? rl_dbg.zww : (rl_am * 10).xxx;
        a = 0; b.rgb = o * o; c.rgb = 0; d.rgb = 0.5; d.a = 1;
    }
}
