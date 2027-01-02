// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_names.hlsl: names of players that burn, freeze, drip. The formulas are those of our notes, which the panel's preview (tools/ban_app/NamesFx.cs) uses too.
 * Three passes a name: its letters, each from its box in the films' letter picture, into a strip (vs_letter, ps_letter); what glows round them, blurred twice (vs_all, ps_glow); one quad round the name in the title's picture (vs_name, ps_name).
 * x runs from the name's left edge, y up from the foot of its letters, both in heights of a capital letter. */
cbuffer names : register(b0)
{
    float4 corner[2];       /* of the quad round the name, as the title's picture has it: place = corner[0].xy + corner[0].zw * x01 + corner[1].xy * y01 */
    float4 a;               /* the name's length, seconds, fade, effect */
    float4 b;               /* pixels of a capital in the strip, up, down, side */
    float4 c1, c2, c3;      /* .w: how bright the film has the text just now, red, green, blue */
    float4 letter[20];      /* left, foot, right, top */
    float4 pic[20];         /* the same in the letter picture */
};
Texture2D letters : register(t0);
Texture2D strip : register(t1);
Texture2D halo : register(t2);
SamplerState lin : register(s0);      /* nothing beyond the edge */
static const float2 STRIP = float2(1024, 136);

struct V { float4 at : SV_Position; float2 p : TEXCOORD0; };
V vs_letter(uint v : SV_VertexID)
{
    const uint i = v / 6u, k = v % 6u; const float2 q = float2(k == 1u || k == 2u || k == 4u, k == 2u || k == 4u || k == 5u); const float4 l = letter[i], u = pic[i]; const float2 n = lerp(l.xy, l.zw, q);
    const float2 px = float2(n.x + b.w, 1 + b.y - n.y) * b.x; V o; o.at = float4(px.x / STRIP.x * 2 - 1, 1 - px.y / STRIP.y * 2, 0, 1); o.p = lerp(u.xy, u.zw, q); return o;
}
float4 ps_letter(V i) : SV_Target { return letters.SampleLevel(lin, i.p, 0).a; }
V vs_all(uint v : SV_VertexID) { V o; o.p = float2(v == 1u ? 2 : 0, v == 2u ? 2 : 0); o.at = float4(o.p.x * 2 - 1, 1 - o.p.y * 2, 0, 1); return o; }
V vs_name(uint v : SV_VertexID)
{
    const float2 q = float2(v == 1u || v == 2u || v == 4u, v == 2u || v == 4u || v == 5u); V o; o.at = float4(corner[0].xy + corner[0].zw * q.x + corner[1].xy * q.y, 0, 1);
    o.p = float2(-b.w + (a.x + 2 * b.w) * q.x, -b.z + (1 + b.y + b.z) * q.y); return o;
}

float cover(float2 p) { return strip.SampleLevel(lin, float2(p.x + b.w, 1 + b.y - p.y) * b.x / STRIP, 0).x; }
float cover(float x, float y) { return cover(float2(x, y)); }
float ring(float2 p, float r)
{
    float o = cover(p), w = 1;
    [loop] for (int q = 1; q < 4; q++) { const float k = exp(-1.6 * (q / 3.0) * (q / 3.0)); w += 8 * k; [loop] for (int j = 0; j < 8; j++) { const float v = (j + .33 * q) * .78539816; o += k * cover(p + r * q / 3.0 * float2(cos(v), sin(v))); } }
    return o / w;
}
float4 ps_glow(V i) : SV_Target { const float2 px = i.p * STRIP / b.x; const float2 p = float2(px.x - b.w, 1 + b.y - px.y); return float4(ring(p, .10), ring(p, .32), 0, 1); }
float2 glow(float2 p) { return halo.SampleLevel(lin, float2(p.x + b.w, 1 + b.y - p.y) * b.x / STRIP, 0).xy; }

float ss(float l, float h, float x) { const float t = saturate((x - l) / (h - l)); return t * t * (3 - 2 * t); }
float h21(float2 p) { float3 q = frac(p.xyx * .1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
float vn(float2 p) { const float2 i = floor(p); float2 f = p - i; f = f * f * (3 - 2 * f); return lerp(lerp(h21(i), h21(i + float2(1, 0)), f.x), lerp(h21(i + float2(0, 1)), h21(i + 1), f.x), f.y); }
float vn(float x, float y) { return vn(float2(x, y)); }
float fbm(float2 p) { return .55 * vn(p) + .30 * vn(p * 2.03 + float2(7.1, 3.7)) + .15 * vn(p * 4.1 + float2(1.3, 9.2)); }
float fbm(float x, float y) { return fbm(float2(x, y)); }
float3 hue(float h) { return saturate(abs(frac(h + float3(0, 2 / 3.0, 1 / 3.0)) * 6 - 3) - 1); }
float4 over(float4 o, float3 c, float k) { return float4(o.rgb * (1 - k) + c * k, o.a * (1 - k) + k); }
float4 add(float4 o, float3 c, float k) { return float4(o.rgb + c * k, max(o.a, saturate(k) * .6)); }

/* Drops that run down from the letters: one in each of cols columns a capital height is wide. A thread, a drop at its end; it grows, falls off and fades. */
float small(float P) { return ss(.028, .055, P); }      /* 1: a letter of 18 pixels or less */
float drips(float2 p, float P, float t, float cols, float seed, float none, float slow, float more, float least, float most)
{
    const float col = floor(p.x * cols), mid = (col + .5) / cols, r = h21(float2(col, seed)), cx = max(abs((frac(p.x * cols) - .5) / cols) - .4 * P, 0), ph = frac(t * (slow + more * r) + r); float D = 9; if (r <= none || cover(mid, p.y) > .5) return 0;
    const float first = ceil(p.y / .085); [loop] for (int i = 0; i < 11; i++) { const float d = (first + i) * .085 - p.y; if (cover(mid, p.y + d) > .5) { D = d; break; } } if (D > 8) return 0;      /* how far under the letter */
    const float le = least + most * ss(0, .72, ph), off = saturate((ph - .72) / .28), soft = P * .5, wide = .022 * ss(.22, 0, D), th = ss(.034 + wide + soft, .012 + wide, cx) * ss(0, .05, le * (1 - .85 * ss(0, .8, off)) - D), e0 = D - (le + .30 * off * off), e = sign(e0) * max(abs(e0) - .3 * P, 0);
    return max(th, ss(.060 + soft, .044, sqrt(cx * cx + e * e * (e < 0 ? .35 : 1))) * ss(1, .75, off)) * lerp(1, ss(.16, .0, p.y), small(P));      /* in small letters nothing runs over the holes of the letters: they must be read */
}

float4 ps_name(V i) : SV_Target
{
    const float x = i.p.x, y = i.p.y, L = a.x, t = a.y; const float2 p = i.p, g12 = glow(p); const float P = abs(ddy(y)) + abs(ddx(y));      /* P: a pixel of the picture: what is thinner gets as wide as one */
    const float l = cover(p), g1 = g12.x, g2 = g12.y; const int k = (int)a.w; const float3 A = c1.rgb, B = c2.rgb, C = c3.rgb;
    float4 o = float4(0, 0, 0, saturate(g1 * 1.6) * .75);      /* a dark edge first: every name can be read on every ground */
    float3 b = A;
    [branch] if (k == 2) { const float w = .5 + .5 * sin(6.2832 * (x / max(L, 3) - t * .35)); b = lerp(A, B, ss(.1, .9, w)); o = over(add(o, b, g2 * .7), b, l); }
    else if (k == 3) { const float h = frac(x * .16 - t * .30 + .04 * sin(y * 3 + t * 2)); o = over(add(o, hue(h), g2 * .8), min(.25 + .85 * hue(h), 1), l); }
    else if (k == 4) {
        float f = 0; const float m = fbm(x * 4.2, y * 2.4 - t * 3), sw = (vn(x * 2.6, y * 2.2 - t * 2.4) - .5) * .5, first = floor(y / .075);
        [loop] for (int j = 0; j < 11; j++) { const float d = y - (first - j) * .075; f = max(f, cover(x + sw * d, y - d) * (1 - d / .8625)); }      /* tongues: the letters once more, as they stand further and further below this place */
        const float fl = saturate(f * 1.7 - m * 1.25) * ss(1.85, .9, y); const float3 c = lerp(lerp(C, B, ss(.12, .60, fl)), A, ss(.75, 1.1, fl));
        o = add(o, C, g2 * .8); o = over(o, c * .9, saturate(fl * 1.5) * (1 - l)); o = over(o, 0, saturate(g1 * 2.4) * .55 * (1 - l));      /* dark between flame and letter */
        b = lerp(A, B, ss(.10, 1, y + .5 * (m - .5))); o = over(o, lerp(b, A, .55 * ss(.55, .75, m)), l); }
    else if (k == 5) {
        b = lerp(B, A, saturate(.25 + .55 * y + .5 * ss(.45, .8, fbm(x * 7, y * 7)))) + saturate(l - cover(x - .035, y + .035)) * .7;
        float ic = 0; const float first = ceil(y / .07), v = vn(x * 9, 3); [loop] for (int j = 0; j < 5; j++) { const float d = (first + j) * .07 - y; ic = max(ic, cover(x, y + d) * saturate(1 - d / .385) * ss(0, .10, v - .30 - 1.57 * d)); }      /* icicles */
        o = add(o, C, g2 * .75); o = over(o, lerp(B, A, .4), ic * (1 - l) * .8);
        const float r = h21(floor(p * 5)), tw = ss(.90, 1, sin(t * 2.2 + r * 40) * .5 + .5); const float2 d = abs(frac(p * 5) - .5); const float st = max(ss(.5, 0, d.x) * ss(.06, 0, d.y), ss(.5, 0, d.y) * ss(.06, 0, d.x)) * tw * (r > .55);
        o = add(over(o, min(b, 1), l), 1, st * saturate(g1 * 2) * .9); }
    else if (k == 6) {
        const float e = cover(x, y + .05) - cover(x, y - .05), v = y + .08 * sin(x * 2.1 + t * .5); b = lerp(C, B, ss(-.05, .40, v)); b = clamp(lerp(b, A, ss(.42, .56, v) * ss(.95, .6, v)) - e * .35, 0, 1.2);
        const float s = ss(.30, 0, abs(x - .45 * y - (frac(t / 2.6) * (L + 5) - 1.5))); o = add(over(add(o, B, g2 * .55), min(b, 1), l), float3(1, .97, .85), l * s * .95);
        const float q = frac(t / 1.3), j = floor(t / 1.3); const float2 d = abs(p - float2(h21(float2(j, 3)) * L, .25 + .65 * h21(float2(j, 9))));
        o = add(o, float3(1, .95, .8), (exp(-d.x * 7) * ss(.05, 0, d.y) + exp(-d.y * 7) * ss(.05, 0, d.x) + .8 * exp(-dot(d, d) * 90)) * sin(q * 3.14159) * .9); }
    else if (k == 7) {
        const float dr = drips(p, P, t, 7, 5, .35, .14, .18, .10, .42), m = fbm(x * 3.2 + t * .25, y * 3.2 - t * .55); b = lerp(B, A, ss(.35, .70, m)); b = lerp(b, C, ss(.35, -.05, y) * .6) + saturate(l - cover(x + .03, y - .05)) * .35;
        o = add(o, B, g2 * (.55 + .2 * sin(t * 2.4))); o = over(o, lerp(B, A, .35), dr * (1 - l) * .95); o = over(o, min(b, 1), l); }
    else if (k == 8) {
        o = add(o, C, g2 * (.7 + .25 * vn(t * 5, 1))); o = over(o, lerp(B, A, saturate(.55 + .45 * y)), l);
        [loop] for (int n = 0; n < 2; n++) {
            const float j = floor(t * 2.6 + n * .5), q = frac(t * 2.6 + n * .5), x0 = h21(float2(j, 11 + n)) * max(L - 1.6, 0), w = 1 + 1.6 * h21(float2(j, 17 + n)), ins = ss(0, .15, x - x0) * ss(0, .15, x0 + w - x);
            const float yy = .5 + .55 * (fbm(x * 2.6 + j * 3.7, j * 1.3 + n) - .5) * 2 + .22 * (vn(x * 11 + j * 5, t * 9) - .5) * 2, d = max(abs(y - yy) - .45 * P, 0); o = add(o, lerp(A, B, .35), (exp(-d * 34) * 1.3 + exp(-d * 9) * .35) * ins * pow(max(1 - q, 1e-4), .7)); } }
    else if (k == 9) {
        const float al = cover(x + .05 * sin(y * 5 + t * 1.7) * ss(.2, 1, y), y), first = floor(y / .16); float sm = 0;
        [loop] for (int j = 0; j < 7; j++) { const float n = first - j, d = y - n * .16; sm += cover(x + (fbm(x * 1.6 + n * 1.7, y * 1.5 - t * .8) - .5) * .9 * d + .12 * d * sin(t + n), y - d) * ss(0, .16, d) * (1 - d / 1.12); }
        const float mi = saturate(sm * .46) * ss(.30, .75, fbm(x * 2.2, y * 2 - t * .75) + .15) * ss(1.9, .8, y); o = add(o, C, g2 * (.75 + .15 * sin(t * 1.3))); o = over(o, lerp(C, B, saturate(mi * 1.6)), mi * .8 * (1 - al));
        o = over(o, lerp(B, A, ss(.25, .7, fbm(x * 2.5 - t * .3, y * 2.5 - t * .6) + .25 * y)), max(al, l * .55)); }
    else if (k == 10) {
        const float dr = drips(p, P, t, 5.5, 2, .40, .09, .10, .04, .52), m = fbm(x * 2.4, y * 1.6 + t * .18), hi = saturate(l - cover(x + .03, y - .045)), wet = ss(.16, 0, abs(y - .74 - .07 * sin(x * 3 + t * .8)));
        b = lerp(lerp(B, C, .75 * ss(.40, .80, m)), A, saturate(hi * .9 + wet * .55)); b = lerp(b, saturate(b * 1.2 + A * .14), small(P)); o = add(o, B, g2 * .55); o = over(o, B, saturate(g1 * 2.2) * (1 - l) * .35); o = over(o, B * .85, dr * (1 - l)); o = over(o, b, l); }
    else if (k == 11) { const float q = frac(t / 1.15), be = exp(-q * 5) + (q > .22 ? .6 * exp(-(q - .22) * 7) : 0); o = over(add(o, A, g2 * (.35 + 1.1 * be)), lerp(A, B, min(be, 1) * .75), l); }
    else if (k == 12) {
        const float h = .48 + .05 * sin(x * 1.7 - t * .9) + .03 * sin(x * 4.1 + t * 1.3); b = y > h ? lerp(B, A, ss(0, .5, y - h)) : lerp(lerp(A * .92, lerp(C, B, .5 * small(P)), ss(0, .05, h - y)), B, ss(.05, .5, h - y));
        b = saturate(b - (cover(x + .03, y - .03) - cover(x - .03, y + .03)) * .5); const float s = ss(.16, 0, abs(x - .5 * y - (frac(t / 3.4) * (L + 6) - 2))); o = add(over(add(o, B, g2 * .35), b, l), 1, l * s); }
    else { const float s = ss(.10, 0, abs(x - .35 * y - (frac(t / 5) * (L + 6) - 1))); o = add(over(add(o, A, g2 * .5), A, l), 1, l * s * .5); }
    return saturate(o) * float4(c1.w, c2.w, c3.w, 1) * a.z;
}
