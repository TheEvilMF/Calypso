// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The last pass over the HLSL of every shader (rsx_texts.h calls it): ONE text for every setting, and less work for the compiler.
 *   pixel : the numbers that depend on the settings (resolution step, size of a texel-addressed texture, shadow map scale) are read from ld_set[],
 *           constants behind fp_alpha that every draw fills (ld_upload_pixel_constants), instead of being written into the text; r[48], h[48] ->
 *           one variable for each register in use
 *   vertex: v[16], r[32], o[16] -> one variable for each register in use; vp_mul for four numbers at once
 * With the numbers in the text a shader and all its pipelines existed once per resolution, shadow size and split-screen view, and each set was
 * compiled when it was first met. A pixel shader compiles in three quarters of the time, a vertex shader in six tenths. Any thread. */
#ifndef RSX_TEXT_FINAL_H
#define RSX_TEXT_FINAL_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* ld_set[0].xy = guest pixels per host pixel, across and down; ld_set[1 + u] = { 1 / width, 1 / height, 1 / depth, host texels per guest texel of a shadow map } of the
 * texture in unit u. The array is as long as the text needs it: one element, or two more than the highest unit in it. */
typedef struct { char* p; size_t n, cap; int bad; } tf_out;
static void tf_put(tf_out* o, const char* s, size_t n) { if (o->bad || o->n + n >= o->cap) { o->bad = 1; return; } memcpy(o->p + o->n, s, n); o->n += n; o->p[o->n] = 0; }
static void tf_str(tf_out* o, const char* s) { tf_put(o, s, strlen(s)); }
static int tf_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
/* "x[12]" at p (p = the letter), not the end of a longer name: length of it and the number, else 0 */
static unsigned tf_reg(const char* in, const char* p, unsigned* no)
{
    if (p[1] != '[' || (p > in && tf_word(p[-1]))) return 0;
    unsigned k = 2, v = 0; while (p[k] >= '0' && p[k] <= '9') v = v * 10 + (unsigned)(p[k++] - '0');
    if (k == 2 || p[k] != ']' || v > 63) return 0; *no = v; return k + 1;
}
static void tf_declare(tf_out* o, const char* type, char kind, const char* sep, unsigned long long use, const char* zero, int* any)
{
    for (unsigned i = 0; i < 64; i++) if (use >> i & 1) { char t[96]; snprintf(t, sizeof t, "%s%c%s%u = %s", *any ? ", " : type, kind, sep, i, zero); tf_str(o, t); *any = 1; }
}
typedef struct { const char *at, *to; char put[72]; } tf_edit;
/* the numbers of the settings -> ld_set[] */
static int tf_constants(const char* in, tf_out* o)
{
    enum { MOST = 256 }; tf_edit* e = (tf_edit*)malloc(MOST * sizeof *e); unsigned n = 0, most = strstr(in, "_rsx_wpos(input.position)") != NULL; const char *p, *q; int ok = e != NULL;      /* most: how many of ld_set[] the text reads */
#define TF_EDIT(a, b) (n < MOST ? (e[n].at = (a), e[n].to = (b), e[n].put[0] = 0, &e[n++]) : (ok = 0, &e[MOST - 1]))
    if (ok && most) {
        static const char* const entry[2] = { "main(PSInput input) : SV_TARGET {\n", "main(PSInput input) {\n" };
        if (!(p = strstr(in, entry[0]))) { if ((p = strstr(in, entry[1]))) p += strlen(entry[1]); } else p += strlen(entry[0]);
        if (p) strcpy(TF_EDIT(p, p)->put, "    input.position.xy = input.position.xy * ld_set[0].xy;\n"); else ok = 0;
    }
    for (p = in; ok && (p = strstr(p, " * float")) != NULL; p += 8) {                    /* " * float2(1, 1)" of rsx_fp_apply_unnorm_scale at the end of a Sample(...) */
        if ((p[8] != '2' && p[8] != '3') || p[9] != '(') continue;
        q = p + 10; q += strspn(q, "0123456789.e+, -"); if (q == p + 10 || q[0] != ')' || q[1] != ')') continue;
        const char* l = p; while (l > in && l[-1] != '\n') l--;
        int unit = -1;
        for (const char* s = l; (s = strstr(s, "rsx_tex")) != NULL && s < p; s += 7) {
            const char* d = s + 7; if (*d == '[') d++; if (*d < '0' || *d > '9') continue;
            char* x; const unsigned u = strtoul(d, &x, 10); if (*x == ']') x++;
            if (!strncmp(x, ".Sample(rsx_samp[", 17)) unit = (int)u;
        }
        if (unit < 0) continue;
        if (unit > 15) { ok = 0; break; } if (most < 2u + (unsigned)unit) most = 2u + (unsigned)unit;
        sprintf(TF_EDIT(p, q + 1)->put, " * ld_set[%d].%s", 1 + unit, p[8] == '3' ? "xyz" : "xy");
    }
    for (p = in; ok && (p = strstr(p, "float4 _rsx_shadow")) != NULL; p += 18) {         /* "float2 uv = coordinate.xy * 2.0 / size;" in the helper of a shadow unit */
        char* x; const unsigned u = strtoul(p + 18, &x, 10); if (x == p + 18 || strncmp(x, "(float3 coordinate) {", 21)) continue;
        if (!(q = strstr(x, "    float2 uv = coordinate.xy"))) continue; q += 29;
        const char* t = strstr(q, " / size;\n"); const char* nl = strchr(q, '\n'); if (!t || !nl || t > nl) continue;
        if (u > 15) { ok = 0; break; } if (most < 2u + u) most = 2u + u;
        sprintf(TF_EDIT(q, t)->put, " * ld_set[%u].w", 1 + u);
    }
    if (ok && most) { if ((p = strstr(in, "    float4 fp_alpha;\n"))) { p += 21; sprintf(TF_EDIT(p, p)->put, "    float4 ld_set[%u];\n", most); } else ok = 0; }
#undef TF_EDIT
    if (ok) {
        for (unsigned i = 1; i < n; i++) { const tf_edit t = e[i]; unsigned j = i; while (j && e[j - 1].at > t.at) { e[j] = e[j - 1]; j--; } e[j] = t; }
        p = in; for (unsigned i = 0; i < n; i++) { tf_put(o, p, (size_t)(e[i].at - p)); tf_str(o, e[i].put); p = e[i].to; } tf_str(o, p);
    }
    free(e); return ok && !o->bad ? 0 : -1;
}
/* Length of the final text, or -1: the text is not in the form the translator writes. */
static int ld_text_final_ps(const char* in, char* out, unsigned cap)
{
    static const char loop[] = "    float4 r[48]; float4 h[48];\n    [unroll] for (int _i = 0; _i < 48; _i++) { r[_i] = (float4)0; h[_i] = (float4)0; }\n";
    const size_t len = strlen(in); char* t = (char*)malloc(len + 8192); if (!t) return -1;
    tf_out a = { t, 0, len + 8192, 0 }, o = { out, 0, cap, 0 }; int r = tf_constants(in, &a), any = 0; const char* at = r ? NULL : strstr(t, loop);
    if (!at) { free(t); return -1; }
    const char* body = at + sizeof loop - 1; unsigned long long use[2] = { 0, 0 }; unsigned no, k;
    for (const char* p = body; *p; p++) if (*p == 'r' || *p == 'h') {
        if ((k = tf_reg(t, p, &no))) { use[*p == 'r'] |= 1ull << no; p += k - 1; }
        else if (p[1] == '[' && !tf_word(p[-1])) { free(t); return -1; }                  /* an index that is not a number: not this way */
    }
    tf_put(&o, t, (size_t)(at - t)); tf_declare(&o, "    float4 ", 'h', "", use[0], "(float4)0", &any); tf_declare(&o, "    float4 ", 'r', "", use[1], "(float4)0", &any); if (any) tf_str(&o, ";\n");
    const char* from = body;
    for (const char* p = body; *p; p++) if ((*p == 'r' || *p == 'h') && (k = tf_reg(t, p, &no))) { tf_put(&o, from, (size_t)(p + 1 - from)); tf_put(&o, p + 2, k - 3); p += k - 1; from = p + 1; }
    tf_str(&o, from); free(t); return o.bad ? -1 : (int)o.n;
}
static int ld_text_final_vs(const char* in, char* out, unsigned cap)
{
    static const char* const cut[6] = {
        "float4 vp_mul(float4 a, float4 b) { return float4(vp_mul1(a.x, b.x), vp_mul1(a.y, b.y), vp_mul1(a.z, b.z), vp_mul1(a.w, b.w)); }\n",
        "    float4 v[16];\n", "    [unroll] for (int _k=0;_k<16;_k++) v[_k]=float4(0,0,0,1);\n",
        "    precise float4 r[32]; precise float4 o[16];\n", "    [unroll] for (int _i=0;_i<32;_i++) r[_i]=(float4)0;\n", "    [unroll] for (int _j=0;_j<16;_j++) o[_j]=float4(0,0,0,1);\n" };
    const char* at[6]; unsigned long long use[3] = { 0, 0, 0 }; unsigned no, k; int any; tf_out o = { out, 0, cap, 0 };
    for (int i = 0; i < 6; i++) { if (!(at[i] = strstr(in, cut[i]))) return -1; if (i && at[i] < at[i - 1]) return -1; }
    const char* from = in; int c = 0;
    for (int pass = 0; pass < 2; pass++) {
        c = 0; from = in;
        for (const char* p = in; *p; p++) {
            if (c < 6 && p == at[c]) {
                if (pass) {
                    tf_put(&o, from, (size_t)(p - from)); any = 0;
                    if (c == 0) tf_str(&o, "float4 vp_mul(float4 a, float4 b) { return (a == 0.0 || b == 0.0) ? (float4)0.0 : a * b; }\n");
                    if (c == 2) { tf_declare(&o, "    float4 ", 'v', "_", use[0], "float4(0,0,0,1)", &any); if (any) tf_str(&o, ";\n"); }
                    if (c == 4) { tf_declare(&o, "    precise float4 ", 'r', "_", use[1], "(float4)0", &any); if (any) tf_str(&o, ";\n"); }
                    if (c == 5) { tf_declare(&o, "    precise float4 ", 'o', "_", use[2], "float4(0,0,0,1)", &any); if (any) tf_str(&o, ";\n"); }
                }
                p += strlen(cut[c++]); from = p; p--; continue;
            }
            const int w = *p == 'v' ? 0 : *p == 'r' ? 1 : *p == 'o' ? 2 : -1;
            if (w < 0 || !(k = tf_reg(in, p, &no))) { if (w >= 0 && p[1] == '[' && (p == in || !tf_word(p[-1]))) return -1; continue; }      /* an index that is not a number: not this way */
            if (!pass) use[w] |= 1ull << no; else { tf_put(&o, from, (size_t)(p + 1 - from)); tf_str(&o, "_"); tf_put(&o, p + 2, k - 3); from = p + k; }
            p += k - 1;
        }
    }
    tf_str(&o, from); return o.bad ? -1 : (int)o.n;
}
#endif
