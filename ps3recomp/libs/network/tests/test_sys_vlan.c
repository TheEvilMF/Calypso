// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * sysNet.c on the players' network (PS3_NET_LAN): what the title's socket calls do there. The network itself (np_vlan.c) is a fake that writes down what it
 * is given and hands in what the tests want. Every host socket is one of 127.0.0.1; one on another address fails the test (Windows would ask about it).
 *
 *   in ps3recomp:  clang-cl /nologo /O2 /D_CRT_SECURE_NO_WARNINGS /I include /Fe:test_sys_vlan.exe libs/network/tests/test_sys_vlan.c
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#pragma comment(lib, "ws2_32.lib")
static int outside;
static int bind_inside(SOCKET s, const struct sockaddr* a, int l) { if (((const uint8_t*)&((const struct sockaddr_in*)a)->sin_addr)[0] != 127) { outside++; WSASetLastError(WSAEACCES); return -1; } return bind(s, a, l); }
#define bind bind_inside
#include "../sysNet.c"

uint8_t* vm_base; int g_resv_store_active = 0; uint32_t g_ww_lo = 0, g_ww_hi = 0;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
int  spu_coh_is_reserved(uint32_t addr) { (void)addr; return 0; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void spu_coh_notify_write(uint32_t addr) { (void)addr; }
void ps3_ww_report_inline(uint32_t addr, uint64_t val, int width) { (void)addr; (void)val; (void)width; }
uint16_t np_psnr_p2p_port(void) { return 3658; }
static int psnr; void np_psnr_set_p2p_sender(np_psnr_p2p_send_fn fn) { (void)fn; psnr++; }
void np_psnr_set_stream_sink(np_psnr_stream_sink_fn fn) { (void)fn; }
int  np_psnr_p2p_filter(void* b, uint32_t* l, uint8_t ip[4], uint16_t* p) { (void)b; (void)l; (void)ip; (void)p; psnr++; return 0; }
int  np_psnr_p2p_route(const void* b, uint32_t l, const uint8_t ip[4], uint16_t p) { (void)b; (void)l; (void)ip; (void)p; psnr++; return 0; }
int64_t np_psnr_stream_connect(const uint8_t ip[4], uint16_t p) { (void)ip; (void)p; psnr++; return -2; }
void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*)) { (void)nid; (void)name; (void)fn; }

/* ---- the network ---- */
static const uint8_t ME[4] = { 10, 77, 3, 4 }, HIM[4] = { 10, 77, 5, 6 }, OTHER[4] = { 10, 77, 7, 8 }, ALL[4] = { 255, 255, 255, 255 }; static np_vlan_packet_fn in;
static struct { int n; uint8_t ip[4]; uint16_t from[2], to[2]; uint8_t d[2048]; uint32_t len; } out;
int  np_vlan_on(void) { return 1; }
void np_vlan_ip(uint8_t ip[4], int wait_ms) { (void)wait_ms; memcpy(ip, ME, 4); }
void np_vlan_handlers(np_vlan_packet_fn fn) { in = fn; }
int  np_vlan_send(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* d, uint32_t len) { out.n++; memcpy(out.ip, ip, 4); memcpy(out.from, from, 4); memcpy(out.to, to, 4); memcpy(out.d, d, len); out.len = len; return 1; }

/* ---- the title ---- */
static int fails, checks;
#define check(c, ...) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAILED (line %d): ", __LINE__); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)
#define G(ea) ((void*)(uintptr_t)(ea))
#define ERR(e) ((int32_t)(0x80010200u | (e)))
enum { TO = 0x1000, FROM = 0x1020, LEN = 0x1040, FDS = 0x1100, SET = 0x1200, TV = 0x1300, ONE = 0x1400, OUT_ = 0x2000, IN_ = 0x4000 };
static void* address(uint32_t ea, const uint8_t ip[4], uint16_t port, uint16_t vport) { memset(vm_base + ea, 0, 16); vm_base[ea] = 16; vm_base[ea + 1] = SYS_NET_AF_INET; vm_write16(ea + 2, port); memcpy(vm_base + ea + 4, ip, 4); vm_write16(ea + 8, vport); return G(ea); }
static int32_t udp(uint16_t port, uint16_t vport) { static const uint8_t any[4]; const int32_t s = sys_net_bnet_socket(2, vport ? SYS_NET_SOCK_DGRAM_P2P : SYS_NET_SOCK_DGRAM, 0); check(s > 0, "socket %d", s); if (port) check(!sys_net_bnet_bind(s, address(TO, any, port, vport), 16), "bind %u", port); return s; }
static int32_t send_to(int32_t s, const uint8_t ip[4], uint16_t port, uint16_t vport, const char* t) { memcpy(vm_base + OUT_, t, strlen(t)); return sys_net_bnet_sendto(s, G(OUT_), (uint32_t)strlen(t), 0, address(TO, ip, port, vport), 16); }
static int32_t hear(int32_t s, int32_t flags) { memset(vm_base + IN_, 0, 64); vm_write32(LEN, 16); return sys_net_bnet_recvfrom(s, G(IN_), 4096, flags, G(FROM), G(LEN)); }
static int heard(int32_t n, const char* t, const uint8_t ip[4], uint16_t port, uint16_t vport) { return n == (int32_t)strlen(t) && !memcmp(vm_base + IN_, t, strlen(t)) && !memcmp(vm_base + FROM + 4, ip, 4) && vm_read16(FROM + 2) == port && (!vport || vm_read16(FROM + 8) == vport); }
static void come(const uint8_t ip[4], uint16_t f, uint16_t fv, uint16_t t, uint16_t tv, const char* d) { const uint16_t from[2] = { f, fv }, to[2] = { t, tv }; in(ip, from, to, d, (uint32_t)strlen(d)); }
#define NOW SYS_NET_MSG_DONTWAIT
static int is_out(const uint8_t ip[4], uint16_t f, uint16_t fv, uint16_t t, uint16_t tv, const char* d) { const int r = out.n == 1 && !memcmp(out.ip, ip, 4) && out.from[0] == f && out.from[1] == fv && out.to[0] == t && out.to[1] == tv && out.len == strlen(d) && !memcmp(out.d, d, out.len); memset(&out, 0, sizeof out); return r; }

static void t_packets(void)
{
    const int32_t a = udp(10029, 0), b = udp(10030, 0), p = udp(3658, 77), q = udp(3658, 78); int32_t n;
    check(send_to(a, HIM, 10029, 0, "to him") == 6 && is_out(HIM, 10029, 0, 10029, 0, "to him"), "to a player"); check(send_to(p, HIM, 3658, 99, "p2p") == 3 && is_out(HIM, 3658, 77, 3658, 99, "p2p"), "to a player, P2P");
    come(HIM, 10029, 0, 10029, 0, "from him"); n = hear(a, 0); check(heard(n, "from him", HIM, 10029, 0), "%d from %u", n, vm_read16(FROM + 2)); check(hear(b, NOW) == ERR(SYS_NET_EWOULDBLOCK), "the wrong socket got it, too");
    come(HIM, 3658, 99, 3658, 78, "p2p in"); n = hear(q, 0); check(heard(n, "p2p in", HIM, 3658, 99), "P2P: %d", n); check(hear(p, NOW) == ERR(SYS_NET_EWOULDBLOCK) && hear(q, NOW) == ERR(SYS_NET_EWOULDBLOCK), "P2P: another one got it, too"); come(HIM, 1, 0, 9999, 0, "nobody"); check(!out.n, "an answer to a packet for nobody");
    /* to all: out, and to our own sockets with that port */
    check(send_to(a, ALL, 10030, 0, "hello all") == 9 && is_out(ALL, 10029, 0, 10030, 0, "hello all"), "to everybody"); n = hear(b, 0); check(heard(n, "hello all", ME, 10029, 0), "our own broadcast: %d", n);
    /* to ourselves: stays here */
    const uint8_t lo[4] = { 127, 0, 0, 1 }; check(send_to(a, ME, 10030, 0, "me") == 2 && !out.n, "to ourselves went out"); n = hear(b, 0); check(heard(n, "me", ME, 10029, 0), "to ourselves: %d", n); check(send_to(a, lo, 10030, 0, "lo") == 2 && !out.n, "to 127.0.0.1 went out"); n = hear(b, 0); check(heard(n, "lo", ME, 10029, 0), "to 127.0.0.1: %d", n);
    /* the search for a router: "sent", and that is all */
    const uint8_t upnp[4] = { 239, 255, 255, 250 }, mc[4] = { 224, 0, 0, 1 }; check(send_to(a, upnp, 1900, 0, "M-SEARCH * HTTP/1.1") == 19 && send_to(a, mc, 10030, 0, "x") == 1 && !out.n && hear(b, NOW) == ERR(SYS_NET_EWOULDBLOCK), "multicast went somewhere");
    /* sizes; no port of its own yet; what is told about the socket */
    memset(vm_base + OUT_, 'x', 2049); check(sys_net_bnet_sendto(a, G(OUT_), 2048, 0, address(TO, HIM, 10029, 0), 16) == 2048 && out.len == 2048, "2048 bytes"); out.n = 0; check(sys_net_bnet_sendto(a, G(OUT_), 2049, 0, address(TO, HIM, 10029, 0), 16) == ERR(SYS_NET_EMSGSIZE) && !out.n, "2049 bytes");
    come(HIM, 5, 0, 10029, 0, "longer than the buffer"); vm_write32(LEN, 16); check(sys_net_bnet_recvfrom(a, G(IN_), 6, 0, G(FROM), G(LEN)) == 6 && !memcmp(vm_base + IN_, "longer", 6), "a short buffer"); check(hear(a, NOW) == ERR(SYS_NET_EWOULDBLOCK), "the rest came again");
    const int32_t c = udp(0, 0); check(send_to(c, HIM, 10029, 0, "x") == 1 && out.n == 1 && out.from[0] >= 49152, "from port %u", out.from[0]); const uint16_t port = out.from[0]; out.n = 0; come(HIM, 10029, 0, port, 0, "answer"); n = hear(c, 0); check(heard(n, "answer", HIM, 10029, 0), "an answer to it: %d", n);
    vm_write32(LEN, 16); check(!sys_net_bnet_getsockname(a, G(FROM), G(LEN)) && !memcmp(vm_base + FROM + 4, ME, 4) && vm_read16(FROM + 2) == 10029, "getsockname"); static const uint8_t any[4]; const int32_t d = udp(0, 0); check(sys_net_bnet_bind(d, address(TO, any, 10029, 0), 16) == ERR(SYS_NET_EADDRINUSE), "a port twice");
    const int32_t all[] = { a, b, c, d, p, q }; for (int i = 0; i < 6; i++) check(!sys_net_bnet_close(all[i]), "close");
}
/* A socket that is connected hears only that one. */
static void t_connected(void)
{
    const int32_t a = udp(10029, 0); int32_t n; check(sys_net_bnet_send(a, G(OUT_), 1, 0) == ERR(SYS_NET_ENOTCONN), "send without a partner"); check(!sys_net_bnet_connect(a, address(TO, HIM, 10029, 0), 16), "connect"); memcpy(vm_base + OUT_, "hi", 2); check(sys_net_bnet_send(a, G(OUT_), 2, 0) == 2 && is_out(HIM, 10029, 0, 10029, 0, "hi"), "send");
    come(OTHER, 10029, 0, 10029, 0, "no"); come(HIM, 10030, 0, 10029, 0, "no"); come(HIM, 10029, 0, 10029, 0, "yes"); n = hear(a, 0); check(heard(n, "yes", HIM, 10029, 0) && hear(a, NOW) == ERR(SYS_NET_EWOULDBLOCK), "%d", n); vm_write32(LEN, 16); check(!sys_net_bnet_getpeername(a, G(FROM), G(LEN)) && !memcmp(vm_base + FROM + 4, HIM, 4) && vm_read16(FROM + 2) == 10029, "getpeername");
    const uint8_t none[4] = { 0 }; check(!sys_net_bnet_connect(a, address(TO, none, 0, 0), 16), "connect to nobody"); come(OTHER, 10029, 0, 10029, 0, "again"); n = hear(a, 0); check(heard(n, "again", OTHER, 10029, 0), "nobody's again: %d", n); sys_net_bnet_close(a);
}
/* TCP: there is none. It says so at once, and nothing waits for ever that can be asked not to. */
static void t_streams(void)
{
    static const int32_t type[2] = { SYS_NET_SOCK_STREAM, SYS_NET_SOCK_STREAM_P2P }; static const uint8_t any[4];
    for (int k = 0; k < 2; k++) {
        const int32_t s = sys_net_bnet_socket(2, type[k], 0), l = sys_net_bnet_socket(2, type[k], 0); check(s > 0 && l > 0, "sockets"); const uint64_t t = GetTickCount64(); check(sys_net_bnet_connect(s, address(TO, HIM, 80, 3658), 16) == ERR(SYS_NET_ECONNREFUSED) && GetTickCount64() - t < 100, "connect: not refused, or after %d ms", (int)(GetTickCount64() - t));
        vm_write32(ONE, 1); check(!sys_net_bnet_setsockopt(s, 0xFFFF, SYS_NET_SO_NBIO, G(ONE), 4) && sys_net_bnet_connect(s, address(TO, HIM, 80, 3658), 16) == ERR(SYS_NET_ECONNREFUSED), "connect without waiting"); check(sys_net_bnet_send(s, G(OUT_), 4, NOW) < 0 && sys_net_bnet_recv(s, G(IN_), 4, NOW) < 0, "a refused connection takes data");
        check(!sys_net_bnet_bind(l, address(TO, any, 10029, 3658), 16) && !sys_net_bnet_listen(l, 4), "listen"); check(!sys_net_bnet_setsockopt(l, 0xFFFF, SYS_NET_SO_NBIO, G(ONE), 4), "nbio"); vm_write32(LEN, 16); check(sys_net_bnet_accept(l, G(FROM), G(LEN)) == ERR(SYS_NET_EWOULDBLOCK), "accept");
        vm_write32(FDS, (uint32_t)l); vm_write16(FDS + 4, SYS_NET_POLLIN); vm_write16(FDS + 6, 0); check(sys_net_bnet_poll(G(FDS), 1, 20) == 0, "somebody at the door"); come(HIM, 1, 0, 10029, k ? 3658 : 0, "a packet is no connection"); check(sys_net_bnet_poll(G(FDS), 1, 20) == 0, "a packet at the door"); check(!sys_net_bnet_close(s) && !sys_net_bnet_close(l), "close"); }
    check(!out.n, "a stream sent packets");
}
static DWORD WINAPI later(LPVOID u) { (void)u; Sleep(60); come(HIM, 10029, 0, 10029, 0, "late"); return 0; }
static void t_waiting(void)
{
    const int32_t a = udp(10029, 0); int32_t n; for (int k = 0; k < 3; k++) {      /* recvfrom, poll and select wait for the network's thread */
        const uint64_t t = GetTickCount64(); const HANDLE h = CreateThread(NULL, 0, later, NULL, 0, NULL); if (k == 1) { vm_write32(FDS, (uint32_t)a); vm_write16(FDS + 4, SYS_NET_POLLIN); vm_write16(FDS + 6, 0); n = sys_net_bnet_poll(G(FDS), 1, 2000); check(n == 1 && (vm_read16(FDS + 6) & SYS_NET_POLLIN), "poll %d", n); }
        if (k == 2) { memset(vm_base + SET, 0, 128); vm_write32(SET + (uint32_t)a / 32 * 4, 1u << (a % 32)); vm_write64(TV, 2); vm_write64(TV + 8, 0); n = sys_net_bnet_select(a + 1, G(SET), G(0), G(0), G(TV)); check(n == 1 && vm_read32(SET + (uint32_t)a / 32 * 4) == 1u << (a % 32), "select %d", n); }
        n = hear(a, 0); check(heard(n, "late", HIM, 10029, 0), "%d", n); const int ms = (int)(GetTickCount64() - t); check(ms >= 30 && ms < 500, "after %d ms", ms); WaitForSingleObject(h, 1000); CloseHandle(h); }
    vm_write32(ONE, 1); sys_net_bnet_setsockopt(a, 0xFFFF, SYS_NET_SO_NBIO, G(ONE), 4); check(hear(a, 0) == ERR(SYS_NET_EWOULDBLOCK), "a socket that does not wait"); sys_net_bnet_close(a);
}
/* The title opens and closes sockets while the network's thread hands in packets as fast as it can: none gets into the wrong hands. */
static volatile LONG stop; static DWORD WINAPI flood(LPVOID u) { (void)u; char t[16]; for (uint32_t i = 0; !stop; i++) { const uint16_t p = (uint16_t)(11000 + i % 20); snprintf(t, sizeof t, "%u", p); come(HIM, 1, 0, p, 0, t); } return 0; }
static void t_busy(void)
{
    const HANDLE h = CreateThread(NULL, 0, flood, NULL, 0, NULL); int32_t s[20] = { 0 }; int got = 0, wrong = 0; uint32_t r = 1; const uint64_t end = GetTickCount64() + 3000; int rounds = 0;
    for (; GetTickCount64() < end; rounds++) {
        r = r * 1103515245 + 12345; const int i = (int)(r >> 16) % 20; if (!s[i]) s[i] = udp((uint16_t)(11000 + i), 0); else if (r >> 28 < 4) { sys_net_bnet_close(s[i]); s[i] = 0; continue; }
        char t[16]; snprintf(t, sizeof t, "%d", 11000 + i); for (int k = 0; k < 5; k++) { const int32_t n = hear(s[i], NOW); if (n < 0) break; got++; wrong += !heard(n, t, HIM, 1, 0); } }
    stop = 1; WaitForSingleObject(h, 1000); for (int i = 0; i < 20; i++) if (s[i]) sys_net_bnet_close(s[i]); check(got > 100 && !wrong, "%d of %d packets in the wrong hands", wrong, got); int left = 0; for (int i = 1; i < SYS_NET_MAX_SOCKETS; i++) left += s_sockets[i].in_use; check(!left, "%d sockets left", left); fprintf(stderr, "sockets opened and closed under fire: %d rounds, %d packets, %d in the wrong hands\n", rounds, got, wrong);
}
int main(void)
{
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); vm_base = VirtualAlloc(NULL, 1 << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); FILE* quiet = freopen("NUL", "w", stdout); (void)quiet; setvbuf(stderr, NULL, _IONBF, 0);
    t_packets(); t_connected(); t_streams(); t_waiting(); t_busy(); check(!outside, "%d sockets outside 127.0.0.1", outside); check(!psnr, "psnr was asked %d times", psnr); fprintf(stderr, "test_sys_vlan: %d checks, %d failed\n", checks, fails); return fails;
}
