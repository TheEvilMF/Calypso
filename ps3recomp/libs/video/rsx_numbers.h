// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_numbers.h: the numbers our own passes hand to their shaders, and the order in which a draw is told where its things are (part of rsx_live_draw.c).
 *
 * WHY. 1.1.3 lost Radeon cards (RDNA 2 and RDNA 4, two players, seven logs): every time a read at 0x200000000 for which there is no memory. A Radeon keeps all descriptor tables in one
 * block of 4 GB that begins at that address and hands a shader only the lower half of a table's address, so this looks like a draw whose table came out as 0
 * (from what AMD has published and others have reported; there is no such card here to try it).
 * Two things were special about our lists, and both are gone:
 *
 *   1. The numbers of our own passes stood in the root signature itself, 20 to 48 of them beside the table of pictures (the lamps of Evil HD: 60 of the 64 places D3D12 allows). A card
 *      has few registers for that, a Radeon about 32 in all, and AMD's own advice is to stay under 13. What has no room goes into memory of the driver's, the table's address with it.
 *      The lists that the newer card stood still in (three of the seven) were in the middle of such a chain. Now such a pass has a view of a buffer and a table, 3 to 5 places, like every draw of the title.
 *   2. D3D12 keeps the root arguments of a list as long as its root signature stays, so a change of the pipeline alone was not followed by them: the title's draws set only what differs
 *      (LD_BIND_DEDUPE), the storm, the skull and the embers set them once in front of all their pipelines. It is allowed; a driver has to carry them over to the registers of the new
 *      pipeline, though. Now all of them are set again behind each pipeline, and a list that begins gives every parameter something that is there, asked for or not.
 *
 * No card of ours loses a table, so neither is proven to be the one. LD_ROOT_NUMBERS=1 / LD_ROOT_AGAIN=0 bring back the old way of the first / the second: to measure, and to find out.
 *
 * The buffer: 4 MB which the card reads over the bus, in places of 256 bytes, used round and round and cut in four parts. Each part keeps the number of the last command list that reads
 * it and is not written before the card is through with that list. A picture takes 45 to 180 places: a part comes round after some 90 pictures, and nothing is ever waited for. */
#define NUM_PLACE 256u
#define NUM_PLACES 16384u
#define NUM_PART (NUM_PLACES / 4u)
static struct { ID3D12Resource* buf; u8* map; D3D12_GPU_VIRTUAL_ADDRESS va; u32 at; u64 read[4]; ld_again_t again; } g_num;

static int ld_numbers_in_root(void) { static int v = -1; if (v < 0) { const char* e = getenv("LD_ROOT_NUMBERS"); v = e && e[0] == '1'; } return v; }
static int ld_root_again(void) { static int v = -1; if (v < 0) { const char* e = getenv("LD_ROOT_AGAIN"); v = !(e && e[0] == '0'); } return v && ld_opt(27); }

/* 1: the buffer is there (or not needed). A pass that cannot do without it asks before it begins. */
static int ld_numbers_ready(void)
{
    if (g_num.map || ld_numbers_in_root()) return 1;
    if (g_num.again.n && !ld_again_due(&g_num.again)) return 0;
    ID3D12Resource* const b = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, (UINT64)NUM_PLACES * NUM_PLACE); const D3D12_RANGE none = { 0, 0 }; u8* m = NULL;
    if (!b || FAILED(b->lpVtbl->Map(b, 0, &none, (void**)&m)) || !m) {
        if (b) b->lpVtbl->Release(b);
        if (ld_again_failed(&g_num.again, 1000u) <= 3u) fprintf(stderr, "[passes] no buffer for their numbers, tried again later\n");
        return 0;
    }
    b->lpVtbl->SetName(b, L"numbers of our passes");
    g_num.buf = b; g_num.va = b->lpVtbl->GetGPUVirtualAddress(b); g_num.at = 0; g_num.again.n = 0; memset(g_num.read, 0, sizeof g_num.read); g_num.map = m;
    return 1;
}
/* n numbers (at most 64) for the list being recorded: where the card finds them. 0: nowhere, that pass is not to be drawn. Between any two commands: it hands over no list. */
static D3D12_GPU_VIRTUAL_ADDRESS ld_numbers(const void* p, u32 n)
{
    if (!ld_numbers_ready() || !g_num.map || n * 4u > NUM_PLACE) return 0;
    const u32 part = g_num.at / NUM_PART;
    if (g_num.at % NUM_PART == 0u && g_num.read[part]) {
        if (g_num.read[part] > g.fence_value) {                 /* the list being recorded has gone all the way round: 4096 passes and more in one */
            static u32 said; if (PS3_LOG_FIRST(said, 4)) fprintf(stderr, "[passes] frame %u: more numbers in one command list than there is room for, a pass is left out\n", g_ld_frames);
            return 0;
        }
        ld_wait_fence(g_num.read[part]);
    }
    g_num.read[part] = g.fence_value + 1u;                      /* the list being recorded */
    const u32 at = g_num.at * NUM_PLACE; g_num.at = (g_num.at + 1u) % NUM_PLACES;
    memcpy(g_num.map + at, p, n * 4u);
    return g_num.va + at;
}
/* The place of n numbers in a root signature: cbuffer b<reg>. */
static void ld_numbers_param(D3D12_ROOT_PARAMETER* p, u32 reg, u32 n, D3D12_SHADER_VISIBILITY who)
{
    memset(p, 0, sizeof *p); p->ShaderVisibility = who;
    if (ld_numbers_in_root()) { p->ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p->Constants.ShaderRegister = reg; p->Constants.Num32BitValues = n; }
    else { p->ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p->Descriptor.ShaderRegister = reg; }
}
/* Behind the pipeline and its root signature. 0: nothing can be drawn. */
static int ld_numbers_set(u32 param, const void* p, u32 n)
{
    if (ld_numbers_in_root()) { g.list->lpVtbl->SetGraphicsRoot32BitConstants(g.list, param, n, p, 0); return 1; }
    const D3D12_GPU_VIRTUAL_ADDRESS at = ld_numbers(p, n);
    if (at) g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, param, at);
    return at != 0;
}
