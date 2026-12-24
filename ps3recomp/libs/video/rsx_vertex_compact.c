#include "rsx_vertex_compact.h"
#include "rsx_commands.h"
#include "rsx_vertex_formats.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE4_1__) || defined(__AVX2__)
#include <immintrin.h>
#endif

static float rsx_compact_be_f32(const u8* p)
{
    const u32 w = ((u32)p[0] << 24) | ((u32)p[1] << 16) |
                  ((u32)p[2] << 8) | (u32)p[3];
    float f;
    memcpy(&f, &w, sizeof(f));
    return f;
}

static float rsx_compact_be_f16(const u8* p)
{
    const u16 h = (u16)((p[0] << 8) | p[1]);
    const u32 sign = (u32)(h >> 15) << 31;
    const u32 exp = (h >> 10) & 0x1F;
    const u32 man = h & 0x3FF;
    u32 out;
    if (exp == 0)
        out = sign;
    else if (exp == 31)
        out = sign | 0x7F800000u | (man << 13);
    else
        out = sign | ((exp + 112) << 23) | (man << 13);
    float f;
    memcpy(&f, &out, sizeof(f));
    return f;
}

int rsx_vertex_decode_element(
    u32 type, u32 size, const u8* source, float out[4])
{
    if (!source || !out)
        return 0;
    out[0] = out[1] = out[2] = 0.0f;
    out[3] = 1.0f;
    for (u32 component = 0; component < size && component < 4;
         component++) {
        switch (type) {
        case RSX_VTX_TYPE_FLOAT:
            out[component] = rsx_compact_be_f32(source + component * 4);
            break;
        case RSX_VTX_TYPE_HALF:
            out[component] = rsx_compact_be_f16(source + component * 2);
            break;
        case RSX_VTX_TYPE_UNORM8:
            out[component] = source[component] / 255.0f;
            break;
        case RSX_VTX_TYPE_UINT8:
            out[component] = (float)source[component];
            break;
        case RSX_VTX_TYPE_SNORM16: {
            const s16 value = (s16)(
                (source[component * 2] << 8) | source[component * 2 + 1]);
            out[component] = value / 32767.0f;
            break;
        }
        case RSX_VTX_TYPE_SINT16: {
            const s16 value = (s16)(
                (source[component * 2] << 8) | source[component * 2 + 1]);
            out[component] = (float)value;
            break;
        }
        case RSX_VTX_TYPE_CMP32: {
            const u32 word =
                ((u32)source[0] << 24) | ((u32)source[1] << 16) |
                ((u32)source[2] << 8) | (u32)source[3];
            s32 x = (s32)(word & 0x7FF);
            s32 y = (s32)((word >> 11) & 0x7FF);
            s32 z = (s32)((word >> 22) & 0x3FF);
            if (x & 0x400) x -= 0x800;
            if (y & 0x400) y -= 0x800;
            if (z & 0x200) z -= 0x400;
            out[0] = (float)x / 1023.0f;
            out[1] = (float)y / 1023.0f;
            out[2] = (float)z / 511.0f;
            out[3] = 1.0f;
            return 1;
        }
        default:
            return 0;
        }
    }
    return 1;
}

void rsx_vertex_layout_plan_init(
    rsx_vertex_layout_plan* plan, u32 input_mask)
{
    if (!plan)
        return;
    memset(plan, 0, sizeof(*plan));
    plan->mask = input_mask & 0xFFFFu;
    for (u32 attr = 0; attr < RSX_DSP_NUM_VERTEX_ATTR; attr++)
        plan->slot_by_attr[attr] = -1;
    for (u32 attr = 0; attr < RSX_DSP_NUM_VERTEX_ATTR; attr++) {
        if (!(plan->mask & (1u << attr)))
            continue;
        const u32 slot = plan->count++;
        plan->attrs[slot] = (u8)attr;
        plan->slot_by_attr[attr] = (s8)slot;
    }
    plan->stride = (u32)plan->count * 16u;
}

void rsx_vertex_fetch_default(const rsx_dispatch* rsx, u32 attr, float out[4])
{
    rsx_dsp_vertex_default(rsx, attr, out);
    if (attr != 3)
        return;
    const u32 base = (0x1C00u + attr * 0x10u) >> 2;
    const u32 written = rsx->seen[base] | rsx->seen[base + 1] |
        rsx->seen[base + 2] | rsx->seen[base + 3];
    /* Preserve the legacy white color fallback only for an unwritten
     * attribute. An explicit (0,0,0,1) is shader input, even when it equals
     * the hardware default; a shader may swizzle x into output alpha. */
    if (!written && out[0] == 0.0f && out[1] == 0.0f &&
        out[2] == 0.0f && out[3] == 1.0f)
        out[0] = out[1] = out[2] = 1.0f;
}

void rsx_vertex_fetch_plan_init(
    rsx_vertex_fetch_plan* plan, const rsx_dispatch* rsx,
    const rsx_vertex_layout_plan* layout,
    rsx_vertex_guest_ptr_fn guest_ptr, void* guest_user)
{
    if (!plan || !rsx || !layout)
        return;
    memset(plan, 0, sizeof(*plan));
    plan->layout = *layout;
    plan->base_offset = rsx_dsp_vertex_data_base_offset(rsx);
    plan->divider_mask = rsx_dsp_reg(rsx, 0x1FC0);
    plan->guest_ptr = guest_ptr;
    plan->guest_user = guest_user;
    for (u32 attr = 0; attr < RSX_DSP_NUM_VERTEX_ATTR; attr++) {
        rsx_vertex_fetch_attr* fetch = &plan->attr[attr];
        rsx_dsp_get_vertex_attr(rsx, attr, &fetch->desc);
        fetch->elem_size =
            rsx_vertex_attrib_size(fetch->desc.type, fetch->desc.size);
        fetch->stride =
            fetch->desc.stride ? fetch->desc.stride : fetch->elem_size;
        rsx_vertex_fetch_default(rsx, attr, fetch->default_value);
    }
}

u32 rsx_vertex_inline_layout(
    const rsx_dispatch* rsx, u32 offsets[RSX_DSP_NUM_VERTEX_ATTR])
{
    u32 packed = 0, declared = 0;
    for (u32 attr = 0; attr < RSX_DSP_NUM_VERTEX_ATTR; attr++) {
        rsx_dsp_vertex_attr desc;
        rsx_dsp_get_vertex_attr(rsx, attr, &desc);
        if (offsets)
            offsets[attr] = packed;
        if (!desc.type || !desc.size)
            continue;
        packed += rsx_vertex_attrib_size(desc.type, desc.size);
        if (desc.stride > declared)
            declared = desc.stride;
    }
    return declared ? declared : packed;
}

void rsx_vertex_fetch_plan_set_inline(
    rsx_vertex_fetch_plan* plan, const rsx_dispatch* rsx,
    const u8* data, u32 bytes)
{
    if (!plan)
        return;
    plan->inline_data = NULL;
    plan->inline_bytes = 0;
    if (!data || !bytes || !rsx)
        return;
    plan->inline_stride = rsx_vertex_inline_layout(rsx, plan->inline_off);
    plan->inline_data = data;
    plan->inline_bytes = bytes;
}

#if defined(__SSE4_1__) || defined(__AVX2__)
#define RSX_VC_SSE 1
#else
#define RSX_VC_SSE 0
#endif

void rsx_vertex_refs_run(rsx_vertex_ref* out, u32 first, u32 count, u32 base_index)
{
    u32 i = 0;
#if RSX_VC_SSE
    __m128i v = _mm_add_epi32(_mm_setr_epi32((int)first, (int)base_index, (int)first, (int)base_index), _mm_setr_epi32(0, 0, 1, 0));
    const __m128i two = _mm_setr_epi32(2, 0, 2, 0);
    for (; i + 2u <= count; i += 2u, v = _mm_add_epi32(v, two)) _mm_storeu_si128((__m128i*)(out + i), v);
#endif
    for (; i < count; i++) { out[i].vertex_id = first + i; out[i].base_index = base_index; }
}

u32 rsx_vertex_refs_indices(rsx_vertex_ref* out, const u8* be, int is_u32, u32 count, u32 base_index, int restart_on, u32 restart)
{
    u32 i = 0;
#if RSX_VC_SSE
    const __m128i b = _mm_set1_epi32((int)base_index);
    if (is_u32) {
        const __m128i swap = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), cut = _mm_set1_epi32((int)restart);
        for (; i + 4u <= count; i += 4u) {
            const __m128i v = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(be + (size_t)i * 4u)), swap);
            if (restart_on && _mm_movemask_epi8(_mm_cmpeq_epi32(v, cut))) break;
            _mm_storeu_si128((__m128i*)(out + i), _mm_unpacklo_epi32(v, b));
            _mm_storeu_si128((__m128i*)(out + i + 2), _mm_unpackhi_epi32(v, b));
        }
    } else {
        const __m128i swap = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14), cut = _mm_set1_epi16((short)restart);
        const int cuts = restart_on && restart <= 0xFFFFu;
        for (; i + 8u <= count; i += 8u) {
            const __m128i v = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(be + (size_t)i * 2u)), swap);
            if (cuts && _mm_movemask_epi8(_mm_cmpeq_epi16(v, cut))) break;
            const __m128i lo = _mm_cvtepu16_epi32(v), hi = _mm_cvtepu16_epi32(_mm_srli_si128(v, 8));
            _mm_storeu_si128((__m128i*)(out + i), _mm_unpacklo_epi32(lo, b));
            _mm_storeu_si128((__m128i*)(out + i + 2), _mm_unpackhi_epi32(lo, b));
            _mm_storeu_si128((__m128i*)(out + i + 4), _mm_unpacklo_epi32(hi, b));
            _mm_storeu_si128((__m128i*)(out + i + 6), _mm_unpackhi_epi32(hi, b));
        }
    }
#endif
    for (; i < count; i++) {
        const u8* p = be + (size_t)i * (is_u32 ? 4u : 2u);
        const u32 index = is_u32 ? (((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]) : (u32)((p[0] << 8) | p[1]);
        if (restart_on && index == restart) break;
        out[i].vertex_id = index; out[i].base_index = base_index;
    }
    return i;
}

/* Are the references one run: ids v, v + 1, .. under one base index? */
static int rsx_vertex_refs_are_run(const rsx_vertex_ref* refs, u32 count)
{
    const u32 v0 = refs[0].vertex_id, b0 = refs[0].base_index;
    u32 i = 0;
#if RSX_VC_SSE
    __m128i v = _mm_setr_epi32((int)v0, (int)b0, (int)(v0 + 1u), (int)b0);
    const __m128i two = _mm_setr_epi32(2, 0, 2, 0);
    while (i + 32u <= count) {
        __m128i bad = _mm_setzero_si128();
        for (u32 k = 0; k < 32u; k += 2u, v = _mm_add_epi32(v, two))
            bad = _mm_or_si128(bad, _mm_xor_si128(v, _mm_loadu_si128((const __m128i*)(refs + i + k))));
        if (!_mm_testz_si128(bad, bad)) return 0;
        i += 32u;
    }
#endif
    for (; i < count; i++)
        if (refs[i].vertex_id != v0 + i || refs[i].base_index != b0) return 0;
    return 1;
}

/* The elements a run of `count` vertices from v0 reads under a frequency divider (not an ordinary array). */
static void rsx_vertex_run_elements(u32 v0, u32 count, u32 frequency, u32 modulo, u32* first, u32* last)
{
    if (!modulo) { *first = v0 / frequency; *last = (v0 + (count - 1u)) / frequency; return; }
    const u32 e = v0 % frequency;
    if (count >= frequency || e + count > frequency) { *first = 0; *last = frequency - 1u; }
    else { *first = e; *last = e + count - 1u; }
}

void rsx_vertex_fetch_plan_prepare(
    rsx_vertex_fetch_plan* plan, const rsx_vertex_ref* refs, u32 count)
{
    if (!plan)
        return;
    const int run = refs && count && refs[0].vertex_id + (count - 1u) >= refs[0].vertex_id && rsx_vertex_refs_are_run(refs, count);
    /* Ordinary per-vertex attributes (rsx_vertex_freq_plain) all span the same
     * elements: find them once for the draw instead of once per attribute.
     * The per-attribute walk was 2.2 ms of the RSX thread a frame in
     * inFAMOUS 2's New Marais. */
    int plain_known = 0;
    u32 plain_first = UINT_MAX, plain_last = 0;
    for (u32 slot = 0; slot < plan->layout.count; slot++) {
        const u32 attr = plan->layout.attrs[slot];
        rsx_vertex_fetch_attr* fetch = &plan->attr[attr];
        fetch->stable_base = NULL;
        fetch->stable_first = 0;
        fetch->stable_last = 0;
        if (!refs || !count ||
            !fetch->desc.type || !fetch->desc.size || !fetch->elem_size)
            continue;

        /* INLINE_ARRAY: the stream is already one contiguous, correctly
         * strided array per attribute, which is exactly what stable_base
         * describes -- so it needs no resolver and no bounds fallback, only
         * the right base. */
        if (plan->inline_data) {
            const u32 stride =
                plan->inline_stride ? plan->inline_stride : fetch->stride;
            const u32 off = plan->inline_off[attr];
            if (!stride || off + fetch->elem_size > stride)
                continue;
            const u32 verts = plan->inline_bytes / stride;
            if (!verts)
                continue;
            fetch->stride = stride;
            fetch->stable_base = plan->inline_data + off;
            fetch->stable_first = 0;
            fetch->stable_last = verts - 1;
            continue;
        }

        if (!plan->guest_ptr)
            continue;

        u32 first = UINT_MAX;
        u32 last = 0;
        if (rsx_vertex_freq_plain(fetch->desc.frequency,
                                  (plan->divider_mask >> attr) & 1u)) {
            if (!plain_known) {
                plain_known = 1;
                const u32 e0 = run ? rsx_vertex_element_index(refs[0].vertex_id, refs[0].base_index, 0, 0) : 0;
                if (run && count - 1u <= 0x000FFFFFu - e0) {
                    plain_first = e0;
                    plain_last = e0 + (count - 1u);
                } else for (u32 i = 0; i < count; i++) {
                    const u32 element = rsx_vertex_element_index(
                        refs[i].vertex_id, refs[i].base_index, 0, 0);
                    if (element < plain_first) plain_first = element;
                    if (element > plain_last) plain_last = element;
                }
            }
            first = plain_first;
            last = plain_last;
        } else if (run) {
            rsx_vertex_run_elements(refs[0].vertex_id, count, fetch->desc.frequency,
                                    (plan->divider_mask >> attr) & 1u, &first, &last);
        } else for (u32 i = 0; i < count; i++) {
            const u32 element = rsx_vertex_element_index(
                refs[i].vertex_id, refs[i].base_index,
                fetch->desc.frequency,
                (plan->divider_mask >> attr) & 1u);
            if (element < first) first = element;
            if (element > last) last = element;
        }

        const u64 prefix = rsx_dsp_resolve_vertex_offset(
            plan->base_offset, fetch->desc.offset);
        const u64 start = prefix + (u64)first * fetch->stride;
        const u64 end =
            prefix + (u64)last * fetch->stride + fetch->elem_size;
        if (start > UINT_MAX || end > 0x100000000ull || end <= start ||
            end - start > UINT_MAX)
            continue;

        const u8* base = plan->guest_ptr(
            plan->guest_user, fetch->desc.location, (u32)start,
            (u32)(end - start));
        if (!base)
            continue;
        fetch->stable_base = base;
        fetch->stable_first = first;
        fetch->stable_last = last;
    }
}

/* One attribute of one vertex, exactly as rsx_vertex_fetch_one does it. */
static int rsx_vertex_fetch_attr_value(
    const rsx_vertex_fetch_plan* plan, u32 attr,
    const rsx_vertex_ref* ref, float* value)
{
    const rsx_vertex_fetch_attr* fetch = &plan->attr[attr];
    if (!fetch->desc.type || !fetch->desc.size) {
        memcpy(value, fetch->default_value, 16);
        return 1;
    }

    const u32 element = rsx_vertex_element_index(
        ref->vertex_id, ref->base_index, fetch->desc.frequency,
        (plan->divider_mask >> attr) & 1u);
    const u8* source = NULL;
    if (fetch->stable_base &&
        element >= fetch->stable_first && element <= fetch->stable_last) {
        source = fetch->stable_base +
            (u64)(element - fetch->stable_first) * fetch->stride;
    } else if (plan->inline_data) {
        /* An inline draw has no vertex array to fall back to: the array
         * offsets still hold whatever the last ordinary draw bound, and
         * reading them would feed this draw another mesh's vertices.
         * An attribute the stream does not supply gets its default,
         * which is what the hardware feeds. */
        source = NULL;
    } else if (plan->guest_ptr) {
        const u32 offset =
            rsx_dsp_resolve_vertex_offset(plan->base_offset,
                                          fetch->desc.offset) +
            element * fetch->stride;
        source = plan->guest_ptr(
            plan->guest_user, fetch->desc.location, offset,
            fetch->elem_size);
    }

    if (source && rsx_vertex_decode_element(
            fetch->desc.type, fetch->desc.size, source, value))
        return 1;
    if (attr == 0)
        return 0;
    memcpy(value, fetch->default_value, 16);
    return 1;
}

int rsx_vertex_fetch_one(
    const rsx_vertex_fetch_plan* plan, const rsx_vertex_ref* ref, u8* out)
{
    if (!plan || !ref || (!out && plan->layout.stride))
        return 0;
    for (u32 slot = 0; slot < plan->layout.count; slot++)
        if (!rsx_vertex_fetch_attr_value(plan, plan->layout.attrs[slot], ref,
                                   (float*)(out + slot * 16u)))
            return 0;
    return 1;
}

/* The stable-range loop for one attribute and one vertex type: `decode`
 * reads `src` into `v` (pre-set to 0,0,0,1) for components c < n. Elements
 * outside the stable range take the one-vertex path. */
#define RSX_FETCH_LOOP(decode)                                                  \
    for (u32 i = 0; i < count; i++) {                                           \
        float* v = (float*)(out + (size_t)i * stride + slot * 16u);             \
        const u32 element = plain                                               \
            ? ((refs[i].vertex_id + refs[i].base_index) & 0x000FFFFFu)          \
            : rsx_vertex_element_index(refs[i].vertex_id, refs[i].base_index,   \
                                       fetch->desc.frequency, modulo);          \
        if (element - first > span) {                                          \
            if (!rsx_vertex_fetch_attr_value(plan, attr, &refs[i], v)) return 0;      \
            continue;                                                           \
        }                                                                       \
        const u8* src = base + (u64)(element - first) * fstride;                \
        v[0] = v[1] = v[2] = 0.0f; v[3] = 1.0f;                                 \
        for (u32 c = 0; c < n; c++) { decode; }                                 \
    }

/* `count` consecutive elements, fstride apart, into float4s stride apart: every type but CMP32. */
static void rsx_vertex_decode_run(u32 type, u32 size, const u8* src, u32 fstride, u32 elem_size, u32 count, u8* dst, u32 stride)
{
    const u32 n = size < 4 ? size : 4;
    /* Elements [0, ns) can be read L bytes at a time without leaving the stream (the
     * last ones are read one component at a time): a wide load reads past the end of
     * its own element, into the next. */
    const size_t total = (size_t)(count - 1u) * fstride + elem_size;
#define RSX_SEQ_WIDE(L) ((total) >= (size_t)(L) ? (fstride ? (u32)(((total) - (size_t)(L)) / fstride + 1u < count ? ((total) - (size_t)(L)) / fstride + 1u : count) : count) : 0u)
    u32 i = 0;
#define RSX_FETCH_SEQ(decode)                                                   \
    for (; i < count; i++, src += fstride, dst += stride) {         \
        float* v = (float*)dst;                                     \
        v[0] = v[1] = v[2] = 0.0f; v[3] = 1.0f;                     \
        for (u32 c = 0; c < n; c++) { decode; }                     \
    }
#if defined(__SSE4_1__) || defined(__AVX2__)
    /* lanes < n keep the converted value; the others are (0, 0, 0, 1) */
    const __m128i keep = _mm_cmpgt_epi32(_mm_set1_epi32((int)n), _mm_setr_epi32(0, 1, 2, 3));
    const __m128 fill = _mm_andnot_ps(_mm_castsi128_ps(keep), _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f));
    const __m128i swap32 = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    const __m128i swap16 = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
#endif
    switch (type) {
    case RSX_VTX_TYPE_FLOAT:
#if defined(__SSE4_1__) || defined(__AVX2__)
        if (n >= 3) {
            const u32 ns = RSX_SEQ_WIDE(16);
            for (; i < ns; i++, src += fstride, dst += stride) {
                const __m128i w = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)src), swap32);
                _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(_mm_castsi128_ps(w), _mm_castsi128_ps(keep)), fill));
            }
        } else if (n == 2) {
            const u32 ns = RSX_SEQ_WIDE(8);
            for (; i < ns; i++, src += fstride, dst += stride) {
                const __m128i w = _mm_shuffle_epi8(_mm_loadl_epi64((const __m128i*)src), swap32);
                _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(_mm_castsi128_ps(w), _mm_castsi128_ps(keep)), fill));
            }
        }
#endif
        RSX_FETCH_SEQ(v[c] = rsx_compact_be_f32(src + c * 4))
        break;
    case RSX_VTX_TYPE_HALF: {
#if defined(__SSE4_1__) || defined(__AVX2__)
        /* the same arithmetic as rsx_compact_be_f16, four halves at a time */
        const u32 ns = RSX_SEQ_WIDE(8);
        const __m128i zero = _mm_setzero_si128();
        for (; i < ns; i++, src += fstride, dst += stride) {
            const __m128i h = _mm_cvtepu16_epi32(_mm_shuffle_epi8(_mm_loadl_epi64((const __m128i*)src), swap16));
            const __m128i sign = _mm_slli_epi32(_mm_and_si128(h, _mm_set1_epi32(0x8000)), 16);
            const __m128i ex = _mm_and_si128(_mm_srli_epi32(h, 10), _mm_set1_epi32(0x1F));
            const __m128i man = _mm_slli_epi32(_mm_and_si128(h, _mm_set1_epi32(0x3FF)), 13);
            const __m128i normal = _mm_or_si128(_mm_or_si128(sign, man), _mm_slli_epi32(_mm_add_epi32(ex, _mm_set1_epi32(112)), 23));
            const __m128i infnan = _mm_or_si128(_mm_or_si128(sign, man), _mm_set1_epi32(0x7F800000));
            const __m128i is0 = _mm_cmpeq_epi32(ex, zero), is31 = _mm_cmpeq_epi32(ex, _mm_set1_epi32(31));
            __m128i r = _mm_blendv_epi8(normal, infnan, is31);
            r = _mm_blendv_epi8(r, sign, is0);
            _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(_mm_castsi128_ps(r), _mm_castsi128_ps(keep)), fill));
        }
#endif
        RSX_FETCH_SEQ(v[c] = rsx_compact_be_f16(src + c * 2))
        break; }
    case RSX_VTX_TYPE_UNORM8: {
#if defined(__SSE4_1__) || defined(__AVX2__)
        const u32 ns = RSX_SEQ_WIDE(4);
        const __m128 d255 = _mm_set1_ps(255.0f);
        for (; i < ns; i++, src += fstride, dst += stride) {
            int w4; memcpy(&w4, src, 4);
            const __m128 f = _mm_div_ps(_mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128(w4))), d255);
            _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(f, _mm_castsi128_ps(keep)), fill));
        }
#endif
        RSX_FETCH_SEQ(v[c] = src[c] / 255.0f)
        break; }
    case RSX_VTX_TYPE_UINT8: {
#if defined(__SSE4_1__) || defined(__AVX2__)
        const u32 ns = RSX_SEQ_WIDE(4);
        for (; i < ns; i++, src += fstride, dst += stride) {
            int w4; memcpy(&w4, src, 4);
            const __m128 f = _mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128(w4)));
            _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(f, _mm_castsi128_ps(keep)), fill));
        }
#endif
        RSX_FETCH_SEQ(v[c] = (float)src[c])
        break; }
    case RSX_VTX_TYPE_SNORM16: {
#if defined(__SSE4_1__) || defined(__AVX2__)
        const u32 ns = RSX_SEQ_WIDE(8);
        const __m128 d32767 = _mm_set1_ps(32767.0f);
        for (; i < ns; i++, src += fstride, dst += stride) {
            const __m128i h = _mm_cvtepi16_epi32(_mm_shuffle_epi8(_mm_loadl_epi64((const __m128i*)src), swap16));
            const __m128 f = _mm_div_ps(_mm_cvtepi32_ps(h), d32767);
            _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(f, _mm_castsi128_ps(keep)), fill));
        }
#endif
        RSX_FETCH_SEQ(v[c] = (s16)((src[c * 2] << 8) | src[c * 2 + 1]) / 32767.0f)
        break; }
    default: {  /* RSX_VTX_TYPE_SINT16 */
#if defined(__SSE4_1__) || defined(__AVX2__)
        const u32 ns = RSX_SEQ_WIDE(8);
        for (; i < ns; i++, src += fstride, dst += stride) {
            const __m128 f = _mm_cvtepi32_ps(_mm_cvtepi16_epi32(_mm_shuffle_epi8(_mm_loadl_epi64((const __m128i*)src), swap16)));
            _mm_storeu_ps((float*)dst, _mm_or_ps(_mm_and_ps(f, _mm_castsi128_ps(keep)), fill));
        }
#endif
        RSX_FETCH_SEQ(v[c] = (float)(s16)((src[c * 2] << 8) | src[c * 2 + 1]))
        break; }
    }
#undef RSX_SEQ_WIDE
#undef RSX_FETCH_SEQ
}

static void rsx_vertex_put4(u8* dst, const float v[4])
{
#if RSX_VC_SSE
    _mm_storeu_ps((float*)dst, _mm_load_ps(v));
#else
    memcpy(dst, v, 16);
#endif
}

/* An attribute under a frequency divider for a run of vertices from v0: one element for `frequency` vertices
 * (division) or a short table that starts again after `frequency` of them (modulo) -- how particle quads carry
 * their per-particle values and their corners. Each element is converted once, with no division per vertex. */
static void rsx_vertex_divided_run(const rsx_vertex_fetch_attr* fetch, u32 modulo, u32 v0, u32 count, u8* dst, u32 stride)
{
    enum { TAB = 64 };
#if defined(_MSC_VER)
    __declspec(align(16)) float tab[TAB][4];
#else
    float tab[TAB][4] __attribute__((aligned(16)));
#endif
    const u32 f = fetch->desc.frequency, type = fetch->desc.type, size = fetch->desc.size, fs = fetch->stride;
#define RSX_AT(e) (fetch->stable_base + (u64)((e) - fetch->stable_first) * fs)
    if (!modulo) {
        u32 e = v0 / f, left = f - v0 % f, i = 0;
        const u32 last = (v0 + (count - 1u)) / f;
        while (i < count) {
            const u32 m = last - e < TAB ? last - e + 1u : TAB;
            rsx_vertex_decode_run(type, size, RSX_AT(e), fs, fetch->elem_size, m, (u8*)tab, 16u);
            for (u32 k = 0; k < m; k++, left = f) {
                const u32 r = left < count - i ? left : count - i;
                for (u32 q = 0; q < r; q++, dst += stride) rsx_vertex_put4(dst, tab[k]);
                i += r;
            }
            e += m;
        }
        return;
    }
    u32 e = v0 % f;
    if (f <= TAB) {
        u32 lo, hi;
        rsx_vertex_run_elements(v0, count, f, 1u, &lo, &hi);
        rsx_vertex_decode_run(type, size, RSX_AT(lo), fs, fetch->elem_size, hi - lo + 1u, (u8*)tab[lo], 16u);
        for (u32 i = 0; i < count; i++, dst += stride) {
            rsx_vertex_put4(dst, tab[e]);
            if (++e == f) e = 0;
        }
        return;
    }
    for (u32 i = 0; i < count; e = 0) {
        const u32 k = f - e < count - i ? f - e : count - i;
        rsx_vertex_decode_run(type, size, RSX_AT(e), fs, fetch->elem_size, k, dst, stride);
        dst += (size_t)k * stride; i += k;
    }
#undef RSX_AT
}

int rsx_vertex_fetch_many(
    const rsx_vertex_fetch_plan* plan, const rsx_vertex_ref* refs, u32 count,
    u8* out)
{
    if (!plan || (!refs && count) || (!out && plan->layout.stride && count))
        return 0;
    const u32 stride = plan->layout.stride;
    /* A run of consecutive vertices under one base index -- what the dense
     * remap hands over for nearly every indexed mesh, and every non-indexed
     * draw. A per-vertex attribute then walks its source at a fixed stride,
     * with no index arithmetic or range test per vertex. */
    const int sequential = count > 0 && rsx_vertex_refs_are_run(refs, count);
    for (u32 slot = 0; slot < plan->layout.count; slot++) {
        const u32 attr = plan->layout.attrs[slot];
        const rsx_vertex_fetch_attr* fetch = &plan->attr[attr];
        const u8* base = fetch->stable_base;
        const u32 type = fetch->desc.type;
        if (sequential && type >= RSX_VTX_TYPE_SNORM16 && type <= RSX_VTX_TYPE_UINT8 &&
            type != RSX_VTX_TYPE_CMP32 && fetch->desc.size && base &&
            rsx_vertex_freq_plain(fetch->desc.frequency, (plan->divider_mask >> attr) & 1u)) {
            const u32 e0 = (refs[0].vertex_id + refs[0].base_index) & 0x000FFFFFu;
            const u32 e1 = e0 + (count - 1u);
            if (e0 >= fetch->stable_first && e1 <= fetch->stable_last && e1 <= 0x000FFFFFu) {
                const u32 fstride = fetch->stride;
                rsx_vertex_decode_run(type, fetch->desc.size, base + (u64)(e0 - fetch->stable_first) * fstride, fstride,
                                      fetch->elem_size, count, out + slot * 16u, stride);
                continue;
            }
        }
        if (sequential && type >= RSX_VTX_TYPE_SNORM16 && type <= RSX_VTX_TYPE_UINT8 &&
            type != RSX_VTX_TYPE_CMP32 && fetch->desc.size && base &&
            !rsx_vertex_freq_plain(fetch->desc.frequency, (plan->divider_mask >> attr) & 1u) &&
            refs[0].vertex_id + (count - 1u) >= refs[0].vertex_id) {
            const u32 mod = (plan->divider_mask >> attr) & 1u;
            u32 first, last;
            rsx_vertex_run_elements(refs[0].vertex_id, count, fetch->desc.frequency, mod, &first, &last);
            if (first >= fetch->stable_first && last <= fetch->stable_last) {
                rsx_vertex_divided_run(fetch, mod, refs[0].vertex_id, count, out + slot * 16u, stride);
                continue;
            }
        }
        if (!type || !fetch->desc.size || !base) {
            /* absent, or its stream could not be mapped in one piece */
            if (!type || !fetch->desc.size) {
                for (u32 i = 0; i < count; i++) memcpy(out + (size_t)i * stride + slot * 16u, fetch->default_value, 16);
                continue;
            }
        }
        if (!base || type < RSX_VTX_TYPE_SNORM16 || type > RSX_VTX_TYPE_UINT8) {
            for (u32 i = 0; i < count; i++)
                if (!rsx_vertex_fetch_attr_value(plan, attr, &refs[i],
                        (float*)(out + (size_t)i * stride + slot * 16u)))
                    return 0;
            continue;
        }
        const u32 first = fetch->stable_first;
        const u32 span = fetch->stable_last - first;
        const u32 fstride = fetch->stride;
        const u32 modulo = (plan->divider_mask >> attr) & 1u;
        const int plain = rsx_vertex_freq_plain(fetch->desc.frequency, modulo);
        const u32 n = fetch->desc.size < 4 ? fetch->desc.size : 4;
        switch (type) {
        case RSX_VTX_TYPE_FLOAT:
            RSX_FETCH_LOOP(v[c] = rsx_compact_be_f32(src + c * 4))
            break;
        case RSX_VTX_TYPE_HALF:
            RSX_FETCH_LOOP(v[c] = rsx_compact_be_f16(src + c * 2))
            break;
        case RSX_VTX_TYPE_UNORM8:
            RSX_FETCH_LOOP(v[c] = src[c] / 255.0f)
            break;
        case RSX_VTX_TYPE_UINT8:
            RSX_FETCH_LOOP(v[c] = (float)src[c])
            break;
        case RSX_VTX_TYPE_SNORM16:
            RSX_FETCH_LOOP(v[c] = (s16)((src[c * 2] << 8) | src[c * 2 + 1]) / 32767.0f)
            break;
        case RSX_VTX_TYPE_SINT16:
            RSX_FETCH_LOOP(v[c] = (float)(s16)((src[c * 2] << 8) | src[c * 2 + 1]))
            break;
        default:   /* RSX_VTX_TYPE_CMP32: one packed word, whatever the size */
            for (u32 i = 0; i < count; i++)
                if (!rsx_vertex_fetch_attr_value(plan, attr, &refs[i],
                        (float*)(out + (size_t)i * stride + slot * 16u)))
                    return 0;
            break;
        }
    }
    return 1;
}
#undef RSX_FETCH_LOOP

static u64 rsx_vertex_remap_hash(u64 value)
{
    value ^= value >> 33;
    value *= 0xff51afd7ed558ccdull;
    value ^= value >> 33;
    value *= 0xc4ceb9fe1a85ec53ull;
    value ^= value >> 33;
    return value;
}

int rsx_vertex_remap_build(
    rsx_vertex_remap* remap, rsx_vertex_ref* refs, u32 count,
    u32* unique_count)
{
    if (!remap || (!refs && count) || !unique_count)
        return 0;
    *unique_count = count;
    if (!count)
        return 1;

    if (count > remap->occurrence_capacity) {
        u32* occurrences = (u32*)realloc(
            remap->occurrence_to_unique, (size_t)count * sizeof(u32));
        if (!occurrences)
            return 0;
        remap->occurrence_to_unique = occurrences;
        remap->occurrence_capacity = count;
    }

    /* The dense case, which is nearly every indexed mesh: all references
     * share one base index and their vertex ids fill a run no longer than the
     * reference count. Then the run itself is the unique set (id - lowest is
     * the unique index) and no hashing is needed: two linear passes instead of
     * a probe per index. A vertex inside the run that no index names is
     * fetched and never drawn; the run is the range the fetch plan validates
     * as readable in any case. Sparse or mixed-base draws take the hash. */
    {
        const u32 base0 = refs[0].base_index;
        u32 lo = refs[0].vertex_id, hi = refs[0].vertex_id;
        u32 i = 1;
#if RSX_VC_SSE
        if (count >= 8u) {
            __m128i mn = _mm_set1_epi32((int)lo), mx = mn, bad = _mm_setzero_si128();
            const __m128i b = _mm_set1_epi32((int)base0);
            for (i = 0; i + 4u <= count; i += 4u) {
                const __m128 p = _mm_loadu_ps((const float*)(refs + i)), q = _mm_loadu_ps((const float*)(refs + i + 2));
                const __m128i id = _mm_castps_si128(_mm_shuffle_ps(p, q, _MM_SHUFFLE(2, 0, 2, 0)));
                mn = _mm_min_epu32(mn, id); mx = _mm_max_epu32(mx, id);
                bad = _mm_or_si128(bad, _mm_xor_si128(b, _mm_castps_si128(_mm_shuffle_ps(p, q, _MM_SHUFFLE(3, 1, 3, 1)))));
            }
            if (!_mm_testz_si128(bad, bad)) i = count + 1u;      /* mixed bases: the hash below */
            else {
                u32 t[4];
                _mm_storeu_si128((__m128i*)t, mn); for (u32 k = 0; k < 4u; k++) if (t[k] < lo) lo = t[k];
                _mm_storeu_si128((__m128i*)t, mx); for (u32 k = 0; k < 4u; k++) if (t[k] > hi) hi = t[k];
            }
        }
#endif
        for (; i < count; i++) {
            const u32 id = refs[i].vertex_id;
            if (refs[i].base_index != base0) break;
            if (id < lo) lo = id;
            if (id > hi) hi = id;
        }
        /* Strictly shorter than the reference count: a caller reads "as many
         * unique as references" as "nothing was remapped, occurrence order is
         * vertex order", which the run's own order would break. */
        if (i == count && hi - lo < count - 1u) {
            const u32 span = hi - lo + 1u;
            u32 occurrence = 0;
#if RSX_VC_SSE
            const __m128i sub = _mm_set1_epi32((int)lo);
            for (; occurrence + 4u <= count; occurrence += 4u) {
                const __m128 p = _mm_loadu_ps((const float*)(refs + occurrence)), q = _mm_loadu_ps((const float*)(refs + occurrence + 2));
                _mm_storeu_si128((__m128i*)(remap->occurrence_to_unique + occurrence),
                                 _mm_sub_epi32(_mm_castps_si128(_mm_shuffle_ps(p, q, _MM_SHUFFLE(2, 0, 2, 0))), sub));
            }
#endif
            for (; occurrence < count; occurrence++)
                remap->occurrence_to_unique[occurrence] = refs[occurrence].vertex_id - lo;
            rsx_vertex_refs_run(refs, lo, span, base0);
            *unique_count = span;
            return 1;
        }
    }

    if (count > UINT_MAX / 2u)
        return 0;
    u32 slot_capacity = 16u;
    const u32 required_slots = count * 2u;
    while (slot_capacity < required_slots) {
        if (slot_capacity > UINT_MAX / 2u)
            return 0;
        slot_capacity *= 2u;
    }
    if (slot_capacity > remap->slot_capacity) {
        rsx_vertex_remap_slot* slots = (rsx_vertex_remap_slot*)realloc(
            remap->slots, (size_t)slot_capacity * sizeof(*slots));
        if (!slots)
            return 0;
        remap->slots = slots;
        remap->slot_capacity = slot_capacity;
        memset(remap->slots, 0,
               (size_t)remap->slot_capacity * sizeof(*remap->slots));
        remap->generation = 1u;
    } else {
        remap->generation++;
        if (!remap->generation) {
            memset(remap->slots, 0,
                   (size_t)remap->slot_capacity * sizeof(*remap->slots));
            remap->generation = 1u;
        }
    }

    u32 unique = 0;
    const u32 mask = remap->slot_capacity - 1u;
    for (u32 occurrence = 0; occurrence < count; occurrence++) {
        const rsx_vertex_ref ref = refs[occurrence];
        const u64 key = ((u64)ref.base_index << 32) | ref.vertex_id;
        u32 slot_index = (u32)rsx_vertex_remap_hash(key) & mask;
        for (;;) {
            rsx_vertex_remap_slot* slot = &remap->slots[slot_index];
            if (slot->generation != remap->generation) {
                slot->key = key;
                slot->value = unique;
                slot->generation = remap->generation;
                refs[unique] = ref;
                remap->occurrence_to_unique[occurrence] = unique;
                unique++;
                break;
            }
            if (slot->key == key) {
                remap->occurrence_to_unique[occurrence] = slot->value;
                break;
            }
            slot_index = (slot_index + 1u) & mask;
        }
    }
    *unique_count = unique;
    return 1;
}

u32 rsx_vertex_remap_index(
    const rsx_vertex_remap* remap, u32 occurrence)
{
    return remap && occurrence < remap->occurrence_capacity
        ? remap->occurrence_to_unique[occurrence] : occurrence;
}

void rsx_vertex_remap_destroy(rsx_vertex_remap* remap)
{
    if (!remap)
        return;
    free(remap->occurrence_to_unique);
    free(remap->slots);
    memset(remap, 0, sizeof(*remap));
}

int rsx_vertex_topology_plan(
    u32 primitive, int refs_remapped, int* indexed)
{
    if (!indexed)
        return 0;
    switch (primitive) {
    case RSX_PRIMITIVE_TRIANGLES:
        *indexed = refs_remapped != 0;
        return 1;
    case RSX_PRIMITIVE_TRIANGLE_STRIP:
    case RSX_PRIMITIVE_TRIANGLE_FAN:
    case RSX_PRIMITIVE_QUADS:
        *indexed = 1;
        return 1;
    default:
        *indexed = 0;
        return 0;
    }
}
