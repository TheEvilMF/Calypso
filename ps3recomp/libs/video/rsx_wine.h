// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Our shaders for the compiler of Wine (its d3dcompiler_47.dll, seen with 11.0): what it does not know yet is said in other words, the result is the same. Only under Wine:
 * Windows' own compiler gets the texts as they are, and a text's name in the store is that of the text as it is. LD_WINE_HLSL=0: off.
 *   a texture's level of detail (CalculateLevelOfDetail)     worked out from the direction's change over the pixel
 *   the size of a texture that is written to                 what lies outside of it is not written anyway
 *   long loops that are to be unrolled                       as loops: this compiler never comes to an end with them
 *   SV_ClipDistance                                          compiled under another name; the marks that make it one are put into the finished code
 *   Interlocked... on an element of a structured buffer       compiled as it is; the finished code names the element twice, as element and as byte in it, so that every such write went elsewhere
 *                                                            (12-24: sparks without a life, a white ball over the driver). The byte is made 0 in the finished code: ld_wine_atomics
 * Included by rsx_shaders.h. */
#ifndef RSX_WINE_H
#define RSX_WINE_H
static int ld_wine(void)
{
    static int is = -1; if (is >= 0) return is;
    const char* const e = getenv("LD_WINE_HLSL"); const HMODULE nt = GetModuleHandleA("ntdll.dll");
    return is = !(e && *e == '0') && nt && GetProcAddress(nt, "wine_get_version") != NULL;
}
static const char LD_WINE_LOD[] =      /* of the cube's side that the direction r meets; 0 to the last level, as CalculateLevelOfDetail */
    "float lv_lod(TextureCube c, float3 r) { float w, h, n; c.GetDimensions(0, w, h, n); const float3 a = abs(r), m = (a.x >= a.y && a.x >= a.z ? float3(1, 0, 0) : a.y >= a.z ? float3(0, 1, 0) : float3(0, 0, 1)) * (dot(r, a.x >= a.y && a.x >= a.z ? float3(1, 0, 0) : a.y >= a.z ? float3(0, 1, 0) : float3(0, 0, 1)) < 0.0 ? -1.0 : 1.0);\n"
    "    const float k = max(dot(r, m), 1e-6); const float3 x = ddx(r), y = ddy(r), p = (x * k - r * dot(x, m)) / (k * k), q = (y * k - r * dot(y, m)) / (k * k); return clamp(0.5 * log2(max(max(dot(p, p), dot(q, q)), 1e-12)) + log2(w) - 1.0, 0.0, n - 1.0); }\n";
/* The text in Wine's words (free it), its length in *n; NULL: nothing in it to change. *clip: ld_wine_clip has to finish the code. */
static char* ld_wine_text(const char* src, size_t* n, int* clip)
{
    static const struct { const char *from, *to; int what; } say[] = {
        { "LV_CUBE.CalculateLevelOfDetail(LV_CUBES, reflect(I, N))", "lv_lod(LV_CUBE, reflect(I, N))", 1 },      /* livery_hlsl.h */
        { "depth_destination.GetDimensions(width, height);", "width = height = 65535u;", 0 },
        { "SV_ClipDistance", "XX_ClipDistance", 2 },      /* rsx_vp_decompiler.c; as long as the real one */
        /* the parts of Evil HD */
        { "out0.GetDimensions(w, h);", "w = floor((W + 1) / 2); h = floor((H + 1) / 2);", 0 },      /* cs_smaller: as rsx_evil_ref.h makes them */
        { "groupshared float3 part[64];", "", 0 },      /* cs_even: one thread for the work of 64 (memory that threads share cannot be written by a number yet) */
        { "[numthreads(8, 8, 1)] void cs_even(uint2 g : SV_GroupID, uint2 id : SV_GroupThreadID, uint at : SV_GroupIndex)", "[numthreads(1, 1, 1)] void cs_even(uint2 g : SV_GroupID)", 0 },
        { "[unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 5; x++) { const int3 q = int3((float2(id) +", "[loop] for (uint at = 0; at < 64; at++) [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 5; x++) { const int3 q = int3((float2(at & 7, at >> 3) +", 0 },
        { "part[at] = s; GroupMemoryBarrierWithGroupSync(); if (at) return; s = 0; [loop] for (int i = 0; i < 64; i++) s += part[i];", "", 0 },
        { "[unroll] for (int y = 0; y < 8; y++) [unroll] for (int x = 0; x < 12; x++)", "[loop] for (int y = 0; y < 8; y++) [loop] for (int x = 0; x < 12; x++)", 0 },
        { "for (uint y = 0; y < 64; y++) for (uint x = 0; x < 64; x++)", "[loop] for (uint y = 0; y < 64; y++) [loop] for (uint x = 0; x < 64; x++)", 0 },      /* highest, of the relief: 19 s without it */
        { "for (int y = 0; y < 11; y++) for (int x = 0; x < 80; x++)", "[loop] for (int y = 0; y < 11; y++) [loop] for (int x = 0; x < 80; x++)", 0 },      /* ps_lum: 3 s, and 11 beside others */
        { "for (uint y = 0; y < 96; y++) for (uint x = 0; x < 96; x++)", "[loop] for (uint y = 0; y < 96; y++) [loop] for (uint x = 0; x < 96; x++)", 0 },
        /* its live part (rsx_evil_live_hlsl.h): this compiler neither reads nor writes a whole structure in a buffer, and writes a number there only by an atomic exchange. So: one field after the other;
         * where a buffer is written, all of it as numbers. The places of the fields are those of Spark, Piece and Cell there. */
        { "RWByteAddressBuffer UA : register(u4);",
            "RWByteAddressBuffer UA : register(u4); RWStructuredBuffer<uint> UW : register(u4), WS : register(u0), WL : register(u1), WG : register(u2);\n"
            "Spark gS(uint i) { i *= 12; Spark o; o.p = asfloat(uint3(WS[i], WS[i + 1], WS[i + 2])); o.life = asfloat(WS[i + 3]); o.v = asfloat(uint3(WS[i + 4], WS[i + 5], WS[i + 6])); o.heat = asfloat(WS[i + 7]); o.size = asfloat(WS[i + 8]); o.kind = WS[i + 9]; o.seed = asfloat(WS[i + 10]); o.all = asfloat(WS[i + 11]); return o; }\n"
            "void sS(uint i, Spark o) { uint was; i *= 12; InterlockedExchange(WS[i], asuint(o.p.x), was); InterlockedExchange(WS[i + 1], asuint(o.p.y), was); InterlockedExchange(WS[i + 2], asuint(o.p.z), was); InterlockedExchange(WS[i + 3], asuint(o.life), was); InterlockedExchange(WS[i + 4], asuint(o.v.x), was); InterlockedExchange(WS[i + 5], asuint(o.v.y), was); InterlockedExchange(WS[i + 6], asuint(o.v.z), was); InterlockedExchange(WS[i + 7], asuint(o.heat), was); InterlockedExchange(WS[i + 8], asuint(o.size), was); InterlockedExchange(WS[i + 9], o.kind, was); InterlockedExchange(WS[i + 10], asuint(o.seed), was); InterlockedExchange(WS[i + 11], asuint(o.all), was); }\n"
            "Piece gL(uint i) { i *= 20; Piece o; o.p = asfloat(uint3(WL[i], WL[i + 1], WL[i + 2])); o.age = asfloat(WL[i + 3]); o.v = asfloat(uint3(WL[i + 4], WL[i + 5], WL[i + 6])); o.key = WL[i + 7]; o.q = asfloat(uint4(WL[i + 8], WL[i + 9], WL[i + 10], WL[i + 11])); o.w = asfloat(uint3(WL[i + 12], WL[i + 13], WL[i + 14])); o.is = WL[i + 15]; o.lit = asfloat(WL[i + 16]); o.burn = asfloat(WL[i + 17]); o.still = asfloat(WL[i + 18]); o.tint = WL[i + 19]; return o; }\n"
            "void sL(uint i, Piece o) { uint was; i *= 20; InterlockedExchange(WL[i], asuint(o.p.x), was); InterlockedExchange(WL[i + 1], asuint(o.p.y), was); InterlockedExchange(WL[i + 2], asuint(o.p.z), was); InterlockedExchange(WL[i + 3], asuint(o.age), was); InterlockedExchange(WL[i + 4], asuint(o.v.x), was); InterlockedExchange(WL[i + 5], asuint(o.v.y), was); InterlockedExchange(WL[i + 6], asuint(o.v.z), was); InterlockedExchange(WL[i + 7], o.key, was); InterlockedExchange(WL[i + 8], asuint(o.q.x), was); InterlockedExchange(WL[i + 9], asuint(o.q.y), was); InterlockedExchange(WL[i + 10], asuint(o.q.z), was); InterlockedExchange(WL[i + 11], asuint(o.q.w), was); InterlockedExchange(WL[i + 12], asuint(o.w.x), was); InterlockedExchange(WL[i + 13], asuint(o.w.y), was); InterlockedExchange(WL[i + 14], asuint(o.w.z), was); InterlockedExchange(WL[i + 15], o.is, was); InterlockedExchange(WL[i + 16], asuint(o.lit), was); InterlockedExchange(WL[i + 17], asuint(o.burn), was); InterlockedExchange(WL[i + 18], asuint(o.still), was); InterlockedExchange(WL[i + 19], o.tint, was); }\n"
            "Cell gG(uint i) { i *= 4; Cell o; o.z = asfloat(WG[i]); o.key = WG[i + 1]; o.nm = WG[i + 2]; o.col = WG[i + 3]; return o; }\n"
            "void sG(uint i, Cell o) { uint was; i *= 4; InterlockedExchange(WG[i], asuint(o.z), was); InterlockedExchange(WG[i + 1], o.key, was); InterlockedExchange(WG[i + 2], o.nm, was); InterlockedExchange(WG[i + 3], o.col, was); }\n"
            "Spark gTS(uint i) { Spark o; o.p = TS[i].p; o.life = TS[i].life; o.v = TS[i].v; o.heat = TS[i].heat; o.size = TS[i].size; o.kind = TS[i].kind; o.seed = TS[i].seed; o.all = TS[i].all; return o; }\n"
            "Piece gTL(uint i) { Piece o; o.p = TL[i].p; o.age = TL[i].age; o.v = TL[i].v; o.key = TL[i].key; o.q = TL[i].q; o.w = TL[i].w; o.is = TL[i].is; o.lit = TL[i].lit; o.burn = TL[i].burn; o.still = TL[i].still; o.tint = TL[i].tint; return o; }", 0 },
        { "UA.InterlockedAdd(who * 64 + list * 16 + 4, 1, at)", "InterlockedAdd(UW[who * 16 + list * 4 + 1], 1, at)", 0 },
        { "UA.InterlockedAdd(v2 * 64 + 52, 1, q)", "InterlockedAdd(UW[v2 * 16 + 13], 1, q)", 0 },
        { "UI[who * SEES + from + at] = i;", "uint was; InterlockedExchange(UI[who * SEES + from + at], i, was);", 0 },
        { "UG[((k + who) % more.x) * GG + at];", "gG(((k + who) % more.x) * GG + at);", 0 },
        { "UG[((k + who) % more.x) * GG + gat(c)];", "gG(((k + who) % more.x) * GG + gat(c));", 0 },
        { "Cell g = UG[i];", "Cell g = gG(i);", 0 },
        { "UG[i].col = g.col | two;", "uint was; InterlockedExchange(WG[i * 4 + 3], g.col | two, was);", 0 },
        { "UG[i] = g;", "sG(i, g);", 0 },
        { "US[(born.y + i) % SPARKS] = o;", "sS((born.y + i) % SPARKS, o);", 0 },
        { "Spark o = US[i];", "Spark o = gS(i);", 0 },
        { "US[i] = o;", "sS(i, o);", 0 },
        { "UQ[id.x] = 0;", "uint was; InterlockedExchange(UQ[id.x], 0, was);", 0 },
        { "Piece o = UL[at0];", "Piece o = gL(at0);", 0 },
        { "UL[t2 * LITTER + i];", "gL(t2 * LITTER + i);", 0 },
        { "UL[at0] = o;", "sL(at0, o);", 0 },
        { "TL[TI[who * SEES + SPARKS + id]]", "gTL(TI[who * SEES + SPARKS + id])", 0 },
        { "TL[TI[who * SEES + SPARKS + LITTER + id]]", "gTL(TI[who * SEES + SPARKS + LITTER + id])", 0 },
        { "TL[TI[VIEW * SEES + SPARKS + id]]", "gTL(TI[VIEW * SEES + SPARKS + id])", 0 },
        { "TL[TI[VIEW * SEES + SPARKS + LITTER + id]]", "gTL(TI[VIEW * SEES + SPARKS + LITTER + id])", 0 },
        { "TS[TI[who * SEES + id]]", "gTS(TI[who * SEES + id])", 0 } };
    enum { SAY = sizeof say / sizeof *say }; size_t at = 0, o = 0, more = 0; int hits = 0, what = 0; *clip = 0;
    for (size_t i = 0; i + 8u < *n; i++) for (int k = 0; k < SAY; k++) if (src[i] == say[k].from[0]) { const size_t l = strlen(say[k].from); if (i + l <= *n && !memcmp(src + i, say[k].from, l)) { hits++; what |= say[k].what; more += strlen(say[k].to); } }
    if (!hits) return NULL;
    char* const t = malloc(*n + more + sizeof LD_WINE_LOD + 1u); if (!t) return NULL;
    if (what & 1) { memcpy(t, LD_WINE_LOD, sizeof LD_WINE_LOD - 1u); o = sizeof LD_WINE_LOD - 1u; }
    while (at < *n) {
        int k = 0; size_t l = 0;
        for (; k < SAY; k++) if (src[at] == say[k].from[0] && at + (l = strlen(say[k].from)) <= *n && !memcmp(src + at, say[k].from, l)) break;
        if (k == SAY) t[o++] = src[at++]; else { const size_t m = strlen(say[k].to); memcpy(t + o, say[k].to, m); o += m; at += l; }
    }
    t[o] = 0; *n = o; *clip = what >> 1 & 1; return t;
}

/* The mark over a finished program: MD5 with an end of its own. */
static void ld_dxbc_sum(const u8* p, u32 n, u32 out[4])
{
    static const u32 K[64] = { 0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391 };
    static const u8 S[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };
    u32 s[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }; const u32 whole = n / 64u, rest = n % 64u, tail = rest >= 56u ? 2u : 1u;
    for (u32 b = 0; b < whole + tail; b++) {
        u8 c[64]; const u32 w0 = n * 8u, w1 = n * 2u | 1u;
        if (b < whole) memcpy(c, p + b * 64u, 64);
        else {
            memset(c, 0, 64); const int last = b == whole + tail - 1u;
            if (tail == 1u) { memcpy(c, &w0, 4); memcpy(c + 4, p + whole * 64u, rest); c[4u + rest] = 0x80; }
            else if (!last) { memcpy(c, p + whole * 64u, rest); c[rest] = 0x80; }
            else memcpy(c, &w0, 4);
            if (last) memcpy(c + 60, &w1, 4);
        }
        u32 m[16], a = s[0], d = s[3], x = s[1], y = s[2]; memcpy(m, c, 64);
        for (u32 i = 0; i < 64u; i++) {
            u32 f, g_; if (i < 16) { f = (x & y) | (~x & d); g_ = i; } else if (i < 32) { f = (d & x) | (~d & y); g_ = (5u * i + 1u) & 15u; } else if (i < 48) { f = x ^ y ^ d; g_ = (3u * i + 5u) & 15u; } else { f = y ^ (x | ~d); g_ = (7u * i) & 15u; }
            f += a + K[i] + m[g_]; a = d; d = y; y = x; const u32 r = S[(i >> 4) * 4u + (i & 3u)]; x += f << r | f >> (32u - r);
        }
        s[0] += a; s[1] += x; s[2] += y; s[3] += d;
    }
    memcpy(out, s, 16);
}
/* XX_ClipDistance in a vertex program that is finished: its name, its kind in the list of outputs, and its declaration (dcl_output becomes dcl_output_siv ..., clip_distance: one word longer). 1: done. */
static int ld_wine_clip(ID3DBlob** code)
{
    const u8* const p = (*code)->lpVtbl->GetBufferPointer(*code); const u32 n = (u32)(*code)->lpVtbl->GetBufferSize(*code); if (n < 32u || memcmp(p, "DXBC", 4)) return 0;
    u32 count, regs = 0, done = 0; memcpy(&count, p + 28, 4); if (count > 32u || 32u + count * 4u > n) return 0;
    ID3DBlob* b = NULL; if (FAILED(D3DCreateBlob(n + 32u, &b))) return 0;
    u8* const q = b->lpVtbl->GetBufferPointer(b); memset(q, 0, n + 32u); memcpy(q, p, 32); u32 o = 32u + count * 4u;
    for (int pass = 0; pass < 2; pass++) {      /* the list of outputs first: it says which registers */
        o = 32u + count * 4u;
        for (u32 c = 0; c < count; c++) {
            u32 at, size; memcpy(&at, p + 32u + c * 4u, 4); if (at + 8u > n) goto no;
            memcpy(&size, p + at + 4u, 4); if (size > n - at - 8u) goto no;
            memcpy(q + 32u + c * 4u, &o, 4); u8* const t = q + o + 8u; const u8* const f = p + at + 8u;
            if (!pass) { if (memcmp(p + at, "OSGN", 4)) continue; u32 e; memcpy(&e, f, 4); for (u32 i = 0; i < e && 8u + (i + 1u) * 24u <= size; i++) { u32 name, reg; memcpy(&name, f + 8u + i * 24u, 4); memcpy(&reg, f + 8u + i * 24u + 16u, 4); if (name + 16u <= size && !memcmp(f + name, "XX_ClipDistance", 15) && reg < 32u) regs |= 1u << reg; } continue; }
            memcpy(q + o, p + at, 8);
            if (!memcmp(p + at, "SHEX", 4) || !memcmp(p + at, "SHDR", 4)) {
                const u32* const s = (const u32*)f; u32* const d = (u32*)t; const u32 words = size / 4u; u32 i = 2, j = 2; d[0] = s[0];
                while (i < words) {
                    const u32 op = s[i] & 0x7FFu; u32 l = op == 53u ? (i + 1u < words ? s[i + 1u] : 0u) : s[i] >> 24 & 0x7Fu; if (!l || i + l > words) goto no;      /* 53: a block of constants, its length in the next word */
                    if (op == 101u && l == 3u && s[i + 2u] < 32u && regs >> s[i + 2u] & 1u) { if (done >= 8u) goto no; d[j] = (s[i] & ~(0x7FFu | 0x7Fu << 24)) | 103u | 4u << 24; d[j + 1u] = s[i + 1u]; d[j + 2u] = s[i + 2u]; d[j + 3u] = 2u; j += 4u; done++; }
                    else { memcpy(d + j, s + i, l * 4u); j += l; }
                    i += l;
                }
                d[1] = j; const u32 z = j * 4u; memcpy(q + o + 4u, &z, 4); o += 8u + z;
            } else {
                memcpy(t, f, size);
                if (!memcmp(p + at, "OSGN", 4)) { u32 e; memcpy(&e, f, 4); const u32 kind = 2u; for (u32 i = 0; i < e && 8u + (i + 1u) * 24u <= size; i++) { u32 name; memcpy(&name, f + 8u + i * 24u, 4); if (name + 16u <= size && !memcmp(f + name, "XX_ClipDistance", 15)) { memcpy(t + name, "SV", 2); memcpy(t + 8u + i * 24u + 8u, &kind, 4); } } }
                o += 8u + size;
            }
        }
        if (!regs) goto no;
    }
    if (!done) goto no;
    memcpy(q + 24, &o, 4); { u32 sum[4]; ld_dxbc_sum(q + 20, o - 20u, sum); memcpy(q + 4, sum, 16); }
    { ID3DBlob* r = NULL; if (FAILED(D3DCreateBlob(o, &r))) goto no; memcpy(r->lpVtbl->GetBufferPointer(r), q, o); b->lpVtbl->Release(b); (*code)->lpVtbl->Release(*code); *code = r; }
    return 1;
no: b->lpVtbl->Release(b); return 0;
}
/* Words of an operand at s; 0: cannot be read. */
static u32 ld_dxbc_operand(const u32* s, u32 words)
{
    if (!words) return 0; const u32 t = s[0], kind = t >> 12 & 0xFFu; u32 n = 1; if (t >> 31) { while (n < words && s[n] >> 31) n++; n++; }
    if (kind == 4u) n += (t & 3u) == 2u ? 4u : 1u; else if (kind == 5u) n += (t & 3u) == 2u ? 8u : 2u;      /* numbers in the code itself */
    for (u32 d = 0; d < (t >> 20 & 3u); d++) { const u32 how = t >> (22u + d * 3u) & 7u; if (how == 0u || how == 3u) n++; else if (how == 1u) n += 2u; if (how == 4u) return 0; if (how >= 2u) { if (n >= words) return 0; const u32 in = ld_dxbc_operand(s + n, words - n); if (!in) return 0; n += in; } }
    return n <= words ? n : 0;
}
/* atomic_* and imm_atomic_* on a structured buffer: their place is (element, byte in it), and this compiler writes the element into both. Each gets a register of its own in front: mov r.y, 0; mov r.x, element.
 * How many; 0: nothing to do; -1: the code is not as expected. */
static int ld_wine_atomics(ID3DBlob** code)
{
    const u8* const p = (*code)->lpVtbl->GetBufferPointer(*code); const u32 n = (u32)(*code)->lpVtbl->GetBufferSize(*code); if (n < 32u || memcmp(p, "DXBC", 4)) return -1;
    u32 count, structured = 0, temps = ~0u, found = 0; memcpy(&count, p + 28, 4); if (count > 32u || 32u + count * 4u > n) return -1;
    u8* q = NULL; u32 o = 0;
    for (int pass = 0; pass < 2; pass++) {      /* counts first, then writes */
        o = 32u + count * 4u;
        for (u32 c = 0; c < count; c++) {
            u32 at, size; memcpy(&at, p + 32u + c * 4u, 4); if (at + 8u > n) goto no; memcpy(&size, p + at + 4u, 4); if (size > n - at - 8u) goto no;
            if (pass) { memcpy(q + 32u + c * 4u, &o, 4); memcpy(q + o, p + at, 8); }
            if (memcmp(p + at, "SHEX", 4) && memcmp(p + at, "SHDR", 4)) { if (pass) memcpy(q + o + 8u, p + at + 8u, size); o += 8u + size; continue; }
            const u32* const s = (const u32*)(p + at + 8u); u32* const d = pass ? (u32*)(q + o + 8u) : NULL; const u32 words = size / 4u; u32 i = 2, j = 2; if (words < 2u) goto no; if (d) d[0] = s[0];
            while (i < words) {
                const u32 op = s[i] & 0x7FFu; const u32 l = op == 53u ? (i + 1u < words ? s[i + 1u] : 0u) : s[i] >> 24 & 0x7Fu; if (!l || i + l > words) goto no;
                if (op == 158u && l >= 4u && s[i + 2u] < 32u) structured |= 1u << s[i + 2u];      /* dcl_uav_structured */
                if (op == 104u && l == 2u) temps = s[i + 1u];                                       /* dcl_temps */
                if ((op >= 169u && op <= 177u) || (op >= 180u && op <= 189u)) {
                    u32 a = 1; if (op >= 180u) { const u32 k = ld_dxbc_operand(s + i + a, l - a); if (!k) goto no; a += k; }      /* where the old value goes */
                    const u32 k = ld_dxbc_operand(s + i + a, l - a); if (!k || a + k >= l || (s[i + a] >> 12 & 0xFFu) != 30u) goto no;
                    const u32 reg = s[i + a + 1u]; a += k; const u32 m = ld_dxbc_operand(s + i + a, l - a); if (!m) goto no;
                    if (reg < 32u && structured >> reg & 1u && l - m + 2u <= 127u && 3u + m <= 127u) {
                        if (temps == ~0u) goto no;
                        if (d) {
                            u32* const w = d + j; const u32 zero[5] = { 54u | 5u << 24, 0x00100022u, temps, 0x00004001u, 0 }; memcpy(w, zero, sizeof zero);      /* mov rN.y, l(0) */
                            w[5] = 54u | (3u + m) << 24; w[6] = 0x00100012u; w[7] = temps; memcpy(w + 8, s + i + a, m * 4u);                                       /* mov rN.x, element */
                            u32* const x = w + 8u + m; memcpy(x, s + i, a * 4u); x[0] = (s[i] & ~(0x7Fu << 24)) | (l - m + 2u) << 24; x[a] = 0x00100046u; x[a + 1u] = temps; memcpy(x + a + 2u, s + i + a + m, (l - a - m) * 4u);      /* rN.xyxx */
                        }
                        j += 8u + m + l - m + 2u; i += l; found += !pass; continue;
                    }
                }
                if (d) { memcpy(d + j, s + i, l * 4u); if (op == 104u && l == 2u) d[j + 1u] = s[i + 1u] + 1u; }
                j += l; i += l;
            }
            if (d) { d[1] = j; const u32 z = j * 4u; memcpy(q + o + 4u, &z, 4); }
            o += 8u + j * 4u;
        }
        if (!pass) { if (!found) return 0; if (!(q = calloc(1, o))) return -1; memcpy(q, p, 32); }
    }
    { memcpy(q + 24, &o, 4); u32 sum[4]; ld_dxbc_sum(q + 20, o - 20u, sum); memcpy(q + 4, sum, 16); ID3DBlob* r = NULL; if (FAILED(D3DCreateBlob(o, &r))) goto no; memcpy(r->lpVtbl->GetBufferPointer(r), q, o); free(q); (*code)->lpVtbl->Release(*code); *code = r; }
    return (int)found;
no: free(q); return -1;
}
/* LD_HLSL_OUT=<folder>: every text that is compiled, as a file (its #defines in front), and how long that took: to try them one by one. */
static void ld_wine_note(const void* src, size_t n, const char* name, const D3D_SHADER_MACRO* def, const char* entry, const char* target, double ms, HRESULT hr)
{
    static const char* dir = (const char*)-1; static LONG no; if (dir == (const char*)-1) dir = getenv("LD_HLSL_OUT"); if (!dir || !*dir) return;
    char path[600]; u64 h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) h = (h ^ ((const u8*)src)[i]) * 1099511628211ull; for (const D3D_SHADER_MACRO* d = def; d && d->Name; d++) for (const char* c = d->Definition; *c; c++) h = (h ^ (u8)*c) * 1099511628211ull;
    snprintf(path, sizeof path, "%s\\%s.%s.%s.%08X.hlsl", dir, name, entry, target, (u32)(h ^ h >> 32));
    if (ms < 0) { FILE* f = fopen(path, "wb"); if (f) { for (const D3D_SHADER_MACRO* d = def; d && d->Name; d++) fprintf(f, "#define %s %s\n", d->Name, d->Definition); fwrite(src, 1, n, f); fclose(f); } }
    else fprintf(stderr, "[hlsl] %ld %s %s %s %08X: %.0f ms%s\n", InterlockedIncrement(&no), name, entry, target, (u32)(h ^ h >> 32), ms, FAILED(hr) ? ", REFUSED" : "");
}
/* D3DCompile. Now and then Wine's reads where nothing is (wined3d.dll, with nothing wrong in the text; 12-26: three starts of about thirty that had their shaders to make), and the game was gone in its first
 * seconds. The same text once more goes well. What the failed one had in memory stays there. */
static HRESULT ld_wine_d3dcompile(const void* src, size_t n, const char* name, const D3D_SHADER_MACRO* def, ID3DInclude* inc, const char* entry, const char* target, UINT flags, UINT flags2, ID3DBlob** out, ID3DBlob** err)
{
    for (int i = 0; i < 4; i++) {
        if (i) { if (out) *out = NULL; if (err) *err = NULL; Sleep(5); }
        __try { return D3DCompile(src, n, name, def, inc, entry, target, flags, flags2, out, err); }
        __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { fprintf(stderr, "[shaders] Wine's compiler fell over with %s, try %d\n", name, i + 1); }
    }
    return E_FAIL;
}
static HRESULT ld_wine_compile(const void* src, size_t n, const char* name, const D3D_SHADER_MACRO* def, ID3DInclude* inc, const char* entry, const char* target, UINT flags, UINT flags2, ID3DBlob** out, ID3DBlob** err)
{
    size_t m = n; int clip = 0; char* const t = ld_wine_text(src, &m, &clip); LARGE_INTEGER f, a, b; ld_wine_note(src, n, name, def, entry, target, -1.0, S_OK); QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    HRESULT hr = ld_wine_d3dcompile(t ? (const void*)t : src, t ? m : n, name, def, inc, entry, target, flags, flags2, out, err); free(t); QueryPerformanceCounter(&b); ld_wine_note(src, n, name, def, entry, target, 1000.0 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart, hr);
    if (SUCCEEDED(hr) && clip && *out && !ld_wine_clip(out)) { static LONG told; if (!InterlockedExchange(&told, 1)) fprintf(stderr, "[shaders] Wine: a program that cuts at planes was compiled without them\n"); }
    if (SUCCEEDED(hr) && *out && target[0] == 'c' && ld_wine_atomics(out) < 0) { static LONG told; if (!InterlockedExchange(&told, 1)) fprintf(stderr, "[shaders] Wine: a program that counts in buffers could not be put right\n"); }
    return hr;
}
#endif
