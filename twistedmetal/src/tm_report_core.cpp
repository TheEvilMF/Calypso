// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What counts as proof, and the text for the server: tm_report_core.h. The numbers of the title in here were read in its code 1.06 (addresses in our notes, "The game"). */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "tm_report_core.h"

namespace tm_report {
namespace {
constexpr const char* WORD[WORDS] = { "god", "heal", "speed", "ammo", "rate", "turbo" };
/* Fired once a press, by a launcher that then waits its interval: fire, homing, gas can, power, ricochet. Not here: what a shield throws back in its owner's name (0F, 1B), swarmers and shotguns (several shots a press), all specials. */
constexpr int ROUNDS[] = { 0x08, 0x09, 0x0A, 0x0B, 0x0C }; constexpr int FREEZE = 0x1B;

/* god: a hit he says himself he took, and round it his health does not move at all */
constexpr uint32_t BEFORE = 600, AFTER = 300, GAP = 400;      /* ms of his clock: the glance; and packets may be missing for so long in it, else it says nothing */
constexpr double GOD_BAD = 3.0 /* whole healths */, GOD_LEAST = 4 / 1023.0; constexpr int GOD_TIMES = 10; constexpr uint32_t YOUNG = 5000;      /* a new life is safe for a moment */
/* god: this PC sees him hit again and again, and he never says so and never loses anything */
/* A shot that hits in this picture can miss in his, and nobody has measured how often on a bad line: when nine of ten missed, an honest player came to twice 40 hits on the bench, and only the two shooters kept him out. So twice as many of everything. */
constexpr double STONE_SUM = 12.0, STONE_ONE = 2.0, STONE_TIME = 120, STONE_SPREAD = 60, STONE_LEAST = 0.02, STONE_STEP = 0.25; constexpr int STONE_TIMES = 80, STONE_EACH = 20, STONE_BY = 2;
/* Two players can stay in one match and hear nothing of each other: then every shot of the one goes through the other. Only who is known to be heard by him counts: this PC and the host while the line is good, and somebody he has aimed at so
 * long after the first hit (a player who is silent for 30 s is gone from his match). */
constexpr double STONE_HEARD = 35;
/* speed, feet a second: the fastest car of the title with turbo has 305 (160 mph x 1.3), and whoever is carried is no faster than who carries him. The title lets no car go faster than 421 (0x00999050, d_0009.c:2211), whatever it is made to do:
 * a limit near that or above it finds nobody, so none is above SPEED_MOST. The fastest honest one is an added car, Spectre as a ghost: 329, for 3.5 s. */
constexpr double FASTEST = 305, SPEED_ALL = 1.1, SPEED_OWN = 1.5, SPEED_MOST = 385, SPEED_TIME = 5;
constexpr double CLOCK_EVERY = 10, CLOCK_QUICK = 1.2, CLOCK_MEAN = 1.25, CLOCK_MINE = 0.03; constexpr int CLOCK_TIMES = 6;
/* rate: ten shots of one weapon in a third of the time its pause leaves for nine */
constexpr double RATE_MORE = 3; constexpr int RATE_SHOTS = 10, RATE_TIMES = 2;
/* What he can have at most, reckoned along with every shot: full at the start of a life, full after each kill, and all that somebody was seen to pick up for him, at its most. What he fires when there is nothing left is counted.
 * A load is 20 rounds of all weapons together, a pickup 1 to 3 of them; a freeze costs 0.65 of the energy, times the car's factor (0.5 and more); energy is full again after 45 s or more. */
constexpr double LOAD = 24, PICKUP = 4, ROUNDS_OVER = 20, COLD = 0.3, COLD_BACK = 40, COLD_OVER = 12, TANKS_OVER = 4;
/* The button that is sent is the title's own after its look at the tank: below 1/108 of one it is taken away (the three layouts of the buttons, d_0008.c:893, 1117, 1325). So whoever says that he holds it burns, also while a special drives him. Only the mega ram burns nothing,
 * 1.1 s each time (car+0x4CE0 bit 9, 0x002F3C78): that is in the second in 600 that everybody has more. */
/* WHAT NOBODY HEARS OF. Two people are thrown out of a wreck. Whoever runs over the driver gets 20 health, over the gunner a random thing of this map: 1 to 3 rounds, 40 or 100 health or a full tank (0x001CA538, 0x003941E0, 0x00378B58). It happens on his PC
 * alone, no message tells of it. So for each wreck he has come near to, he may have had it: not on the average, but so much that luck cannot do it (of N gunners more than half and four have to bring turbo). */
constexpr double NEAR_WRECK = 200 /* feet: they run about, and his car is looked at five times a second */, WRECK_TIME = 180 /* the title keeps eight of them at most; how long one lives was not found */, GIFT_TANKS = 0.5, GIFT_ROUNDS = 4, GIFT_WHOLES = 0.6; constexpr int GIFT_RISES = 2;
/* Junkyard Dog's taxi, laid down: a shot of type 38 heals 30, of type 39 heals 100 and fills the tank and the energy of ANY other car that drives over it, in a match without teams, too (0x001E12B0, d_001E.c:896). It goes by its shot (0x16), but no message tells
 * who has had it. So each one may have been for each man but who laid it: a whole tank, a whole health, the energy for four freezes; more when packets of who lays them are lost. While one who may lay them (car 908, or he has laid one) is not heard here, he may lay one
 * every 15 s (his special takes 20 s and more), and also after this PC alone has lost him: for the others he plays on. */
constexpr int TAXI_LESS = 0x38, TAXI = 0x39, DOG = 908; constexpr double HELP_TIME = 180 /* so old may one be that a new life still finds; how long it lies was not found */, HELP_EVERY = 15, HELP_RISES = 2, HELP_COLD = 4;

inline uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
inline uint32_t be16(const uint8_t* p) { return (uint32_t)p[0] << 8 | p[1]; }
inline double s16(const uint8_t* p) { return (int16_t)be16(p); }
inline float bef(const uint8_t* p) { const uint32_t u = be32(p); float f; memcpy(&f, &u, 4); return f; }
inline int32_t since(uint32_t a, uint32_t b) { return (int32_t)(a - b); }

struct Found { uint32_t times = 0; double worst = 0, allowed = 0, at = 0; std::string more; bool told = false; };
struct Look { uint32_t clock; uint16_t share; bool shield; };
struct Hurt { uint32_t clock; float share; };
struct From { int n = 0; double sum = 0, first = 0, last = 0, aimed = -1; };

struct Man {
    int place = 0, client = -1; std::string name; uint16_t car = 0; float whole = 0, top = 0, fast = 0, tank = 0; uint8_t side = 2; int32_t score = 0; uint32_t kills = 0, deaths = 0; double dealt = 0, taken = 0, came = 0, seen = 0; uint32_t got = 0, missed = 0; double away = 0;
    Found found[WORDS]; float near[9] = {}; void came_to(int k, double share) { if (share > near[k]) near[k] = (float)std::min(share, 99.0); }
    /* this life */
    bool any = false, dead = false; int vehicle = -1; uint32_t born = 0; double born_at = 0, killed_at = -100;
    Look look[64]; uint32_t looks = 0; Hurt hurt[24]; int hurts = 0; double bad = 0; int bads = 0;
    From from[MOST]; double stone = 0, stone_first = 0, stone_last = -1; int stones = 0;
    int rises = 0, credits = 0; double risen = 0, credit_at = -100;
    double load = LOAD, energy = 1, energy_at = 0, fuel = 1, dry = 0 /* tanks he burnt that he cannot have had */; int streak_was = 0, over = 0, cold = 0, rounds = 0, freezes = 0, picks = 0, fills = 0, gifts = 0 /* wrecks he has been near to */, blown = 0 /* he has blown up so many, as told; the table of the results may know of more */; uint32_t kills_born = 0, all_freezes = 0; int item[4] = { -1, -1, -1, -1 }; double item_at[4] = {}; int items = 0;
    /* the road */
    bool here = false; uint32_t at_clock = 0; double x = 0, y = 0, part = 0, way = 0, says = 0, button = 0, run = 0, run_way = 0;
    std::vector<uint32_t> shot[256]; int rates[256] = {};
    double helps = 0; bool lays = false;      /* taxis he may have had in this life; he has laid one himself */
    void still() { stone = 0; stones = 0; for (auto& f : from) f = {}; }      /* one hit that counts, and it begins anew */
    int streak() const { return std::max(blown, (int)kills - (int)kills_born); }
    void anew(uint32_t clock, double now, uint32_t freezes_so_far)
    {
        any = true; dead = false; born = clock; born_at = now; looks = 0; hurts = 0; still(); rises = credits = 0; risen = 0; rounds = freezes = picks = fills = gifts = blown = 0; all_freezes = freezes_so_far; kills_born = kills; load = LOAD; energy = fuel = 1; energy_at = now; dry = 0; streak_was = over = cold = 0; road();
    }
    void road() { here = false; part = way = says = button = run = run_way = 0; }
    void broken() { looks = 0; hurts = 0; road(); for (int t : ROUNDS) shot[t].clear(); }      /* his clock has jumped */
};
enum { N_HITS, N_BLOCKED, N_HEAL, N_SPEED, N_CLOCK, N_ROUNDS, N_FREEZE, N_RATE, N_TURBO, NEARS };      /* how near to each limit somebody came, 1 = there: for our own tests, to see what honest play leaves */
struct Wreck { double at = -1000, x = 0, y = 0; bool where = false; uint32_t had = 0; };      /* where: it is known where it lies, else everybody is near to it. had: who has been, a bit a place */
struct Line { bool any = false, mark = false; uint32_t no = 0, clock = 0, mark_clock = 0, got = 0, missed = 0; double at = 0, away = 0, mark_at = 0, gain = 0, span = 0; int quick = 0; };
std::string num(double v) { char s[32]; snprintf(s, sizeof s, "%.1f", std::clamp(std::isfinite(v) ? v : 0.0, -1e6, 1e6)); const size_t n = strlen(s); if (n > 2 && !strcmp(s + n - 2, ".0")) s[n - 2] = 0; return s; }
std::string plain(const std::string& s) { std::string o; for (char c : s) if (o.size() < 32) o += c > 0x20 && c < 0x7F ? c : '_'; return o.empty() ? "-" : o; }
bool same(const std::string& a, const std::string& b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return (x >= 'A' && x <= 'Z' ? x + 32 : x) == (y >= 'A' && y <= 'Z' ? y + 32 : y); }); }
}   // namespace

struct Core::In {
    bool on = false; double began = 0, now = 0; World w; std::unique_ptr<Man> man[MOST]; std::vector<std::unique_ptr<Man>> gone; Line line[MOST]; uint32_t freezes = 0; bool marked = false, was_bot[MOST] = {}; Wreck wreck[64]; int wrecks = 0; double wrecked[MOST] = {}, last_x[MOST] = {}, last_y[MOST] = {}; bool placed[MOST] = {}; double mark_at = 0, flew = -100; uint32_t mark_clock = 0;
    struct Help { double at = -1000, much = 0; int place = -1, client = -1; } help[64]; int helped = 0; bool silent[MOST] = {}; double hushed = 0;
    int mates(const Man& m) const { int n = 0; if (w.teams) for (const auto& p : w.at) n += (p.kind == PERSON || p.kind == BOT) && p.side == m.side; return std::max(n - 1, 0); }
    double age(const Man& m, uint32_t clock) const { return std::max(since(clock, m.born), 0) / 1000.0; }
    Man* own(int client, uint32_t place) { Man* m = place < MOST ? man[place].get() : nullptr; return m && m->client == client ? m : nullptr; }
    void saw(Man& m, Word k, double worst, double allowed, const char* more)
    {
        Found& f = m.found[k]; const bool first = !f.times; if (first) f.at = now - began, f.more = more; else if (f.more != more) return;
        f.times++; if (first || worst - allowed > f.worst - f.allowed) f.worst = worst, f.allowed = allowed;
    }
    void leave(int p) { auto& m = man[p]; if (!m) return; note(*m); silent[p] = (m->lays || m->car == DOG) && now - line[m->client & (MOST - 1)].at > 10; if (m->seen - m->came > 5 || std::any_of(m->found, m->found + WORDS, [](const Found& f) { return f.times > 0; })) { if (gone.size() < 64) gone.push_back(std::move(m)); } m.reset(); }
    void note(Man& m) const { const Line& l = line[m.client & (MOST - 1)]; m.got = l.got; m.missed = l.missed; m.away = l.away; }

    void wrecks_at(uint32_t place)      /* a car of anybody has blown up; told several times over, and the table of the results tells it, too */
    {
        if (place >= MOST || (wrecked[place] > 0 && now - wrecked[place] < 4)) return; wrecked[place] = now; Wreck& x = wreck[wrecks++ % 64]; x = {}; x.at = now; x.x = last_x[place]; x.y = last_y[place]; x.where = placed[place];
    }
    void passes(Man& m)      /* five times a second: which wrecks he is near to */
    {
        if (!m.any || m.dead || !w.at[m.place].there) return; const uint32_t bit = 1u << m.place;
        for (Wreck& x : wreck) if (!(x.had & bit) && now - x.at < WRECK_TIME && (!x.where || std::hypot(w.at[m.place].x - x.x, w.at[m.place].y - x.y) < NEAR_WRECK)) x.had |= bit, m.gifts++;
    }

    void helps(int place, int client /* whose word it is; -1: this PC itself */, double much)      /* a taxi lies there */
    {
        if (client >= 0) { const Line& l = line[client]; if (l.got + l.missed) much *= 1 + 4.0 * l.missed / (l.got + l.missed); }
        help[helped++ % 64] = { now, much, place, client }; for (auto& m : man) if (m && !(m->place == place && m->client == client)) m->helps += much;
        if (place >= 0 && place < MOST && man[place] && man[place]->client == client) man[place]->lays = true;
    }
    void hush()      /* with every look at the tables: who may lay them and is not heard */
    {
        const double t = std::clamp(now - hushed, 0.0, 5.0); hushed = now;
        for (int p = 0; p < MOST; p++) {
            const Place& a = w.at[p]; const Man* const o = man[p].get(); const int c = o ? o->client : a.kind == BOT && w.host != w.client ? w.host : -1;
            if (silent[p] || (c >= 0 && c < MOST && (a.car == DOG || (o && o->lays)) && now - line[c].at > 1)) for (auto& m : man) if (m && m->place != p) m->helps += t / HELP_EVERY; }
    }

    /* ---- his health ---- */
    void judge(Man& m)      /* the hits he has told of, once there is a glance long enough behind them */
    {
        const Look& last = m.look[(m.looks - 1) % 64]; int left = 0;
        for (int i = 0; i < m.hurts; i++) {
            const Hurt h = m.hurt[i]; if (since(last.clock, h.clock) < (int32_t)AFTER) { m.hurt[left++] = h; continue; }
            const uint32_t n = std::min(m.looks, 64u); uint32_t k = 0; for (; k < n && since(h.clock, m.look[(m.looks - 1 - k) % 64].clock) < (int32_t)BEFORE; k++) {}
            if (k >= n) continue;      /* not so long in the picture yet */
            bool fell = false, says = true; for (; k > 0; k--) {
                const Look &a = m.look[(m.looks - 1 - k) % 64], &b = m.look[(m.looks - k) % 64];
                if (since(b.clock, a.clock) > (int32_t)GAP || a.shield || b.shield || b.share > a.share) says = false;
                if (b.share < a.share) fell = true; }
            if (fell) { m.bad = std::max(0.0, m.bad - 2 * h.share); if (m.bad <= 0) m.bads = 0; }
            else if (says) { m.bad += h.share; m.bads++; m.came_to(N_HITS, std::min(m.bad / GOD_BAD, (double)m.bads / GOD_TIMES)); if (m.bad >= GOD_BAD && m.bads >= GOD_TIMES) { saw(m, GOD, 100 * m.bad, 100, "hits"); m.found[GOD].times = std::max(m.found[GOD].times, (uint32_t)m.bads); } } }
        m.hurts = left;
    }
    void share(Man& m, uint32_t clock, uint32_t value, bool shield, bool out, int vehicle)
    {
        if (!value || out) { m.dead = true; m.looks = 0; m.hurts = 0; m.still(); m.road(); return; }
        if (!m.any || m.dead || vehicle != m.vehicle) { m.vehicle = vehicle; m.anew(clock, now, freezes); for (Wreck& x : wreck) x.had &= ~(1u << m.place); m.helps = 0; for (const Help& h : help) if (now - h.at < HELP_TIME && !(h.place == m.place && h.client == m.client)) m.helps += h.much; }
        if (m.looks) {
            const uint32_t was = m.look[(m.looks - 1) % 64].share;
            if (value < was) m.still();
            if (value > was + 8 && !w.heals && m.whole > 0) {      /* cars of several parts, each with health of its own: nothing is said about them */
                if (now - m.credit_at > 5) m.credits = 0;
                if (m.credits > 0) m.credits--;
                else {
                    m.rises++; m.risen += (value - was) / 1023.0; const double t = age(m, clock), many = 20 + 2 * (1 + t / 30) + 2 * mates(m) * (1 + t / 20) + GIFT_RISES * m.gifts + HELP_RISES * m.helps, much = 1.5 + t / 40 + mates(m) * (1 + t / 20) + GIFT_WHOLES * m.gifts + m.helps;
                    m.came_to(N_HEAL, std::min(m.rises / many, m.risen / much)); if (m.rises > many && m.risen > much) { saw(m, HEAL, 100 * m.risen, 100 * much, ""); m.found[HEAL].times = std::max(m.found[HEAL].times, (uint32_t)m.rises); } } } }
        m.look[m.looks++ % 64] = { clock, (uint16_t)value, shield }; if (m.hurts) judge(m);
    }

    /* ---- the road ---- */
    void moved(Man& m, uint32_t clock, double x, double y, double says, bool button)
    {
        const double dt = since(clock, m.at_clock) / 1000.0;
        if (!m.here || dt > 0.5 || dt < 0) { m.road(); m.here = true; m.at_clock = clock; m.x = x; m.y = y; return; }
        if (dt == 0) return;
        m.part += dt; m.way += std::hypot(x - m.x, y - m.y); m.says += says * dt; if (button) m.button += dt; m.at_clock = clock; m.x = x; m.y = y;
        if (m.part < 1) return;
        const double t = m.part, real = m.way / t, told = m.says / t, most = std::min(SPEED_MOST, std::max(SPEED_ALL * FASTEST, SPEED_OWN * (double)m.fast)); const bool held = m.button > 0.9 * t; m.part = m.way = m.says = m.button = 0;
        if (m.fast > 0 && now - flew > 30) m.came_to(N_SPEED, std::min(real, told) / most * 0.5);      /* half: one second at it */
        if (m.fast > 0 && now - flew > 30 && real > most && told > most) { m.run += t; m.run_way += real * t; m.came_to(N_SPEED, 0.5 + 0.5 * m.run / SPEED_TIME); if (m.run >= SPEED_TIME) { saw(m, SPEED, m.run_way / m.run, most, ""); m.run = m.run_way = 0; } } else m.run = m.run_way = 0;
        if (held && m.top > 0 && m.tank > 0 && w.at[m.place].there && real > 1.05 * m.top && told > 1.05 * m.top) {
            full(m); m.fuel -= t / m.tank; if (m.fuel < 0) m.dry -= m.fuel, m.fuel = 0;
            const double most_dry = TANKS_OVER + 4 * lost(m) * m.fills + GIFT_TANKS * m.gifts + m.helps + age(m, clock) / 600 + mates(m) * age(m, clock) / 20; m.came_to(N_TURBO, m.dry / most_dry); if (m.dry > most_dry) saw(m, TURBO, m.dry * m.tank, most_dry * m.tank, ""); }
    }

    /* ---- his shots ---- */
    double lost(const Man& m) const { const Line& l = line[m.client & (MOST - 1)]; return l.got + l.missed ? (double)l.missed / (l.got + l.missed) : 0; }
    void full(Man& m) const { if (m.streak() != m.streak_was) { m.streak_was = m.streak(); m.load = LOAD; m.energy = m.fuel = 1; } }      /* from the second kill of a life on; the first counts here, too */
    void fired(Man& m, int type, uint32_t clock)
    {
        const double t = age(m, clock); full(m);
        if (type == FREEZE) {      /* a shield throws freezes back in its owner's name: what all others fire is allowed him, too, and what this PC can have fired */
            m.freezes++; m.energy = std::min(1.0, m.energy + (now - m.energy_at) / COLD_BACK); m.energy_at = now; if (m.energy >= COLD) { m.energy -= COLD; return; }
            m.cold++; const double most = COLD_OVER + (double)(freezes - m.all_freezes) - m.freezes + t / 20 + mates(m) * t / 10 + HELP_COLD * m.helps; if (w.few_shots && most > 0) m.came_to(N_FREEZE, m.cold / most); if (w.few_shots && m.cold > most) saw(m, AMMO, m.freezes, m.freezes - m.cold + std::floor(most), "freeze"); return; }
        if (std::find(std::begin(ROUNDS), std::end(ROUNDS), type) == std::end(ROUNDS)) return;
        m.rounds++;
        if (m.load >= 1) m.load -= 1;
        else { m.over++; const double most = ROUNDS_OVER + 4 * PICKUP * lost(m) * m.picks + GIFT_ROUNDS * m.gifts + t / 12; if (w.few_shots) m.came_to(N_ROUNDS, m.over / most); if (w.few_shots && m.over > most) saw(m, AMMO, m.rounds, m.rounds - m.over + std::floor(most), "rounds"); }
        const double wait = w.interval[type]; if (!(wait >= 0.05 && wait < 60)) return;
        auto& s = m.shot[type]; s.push_back(clock); if (s.size() < (size_t)RATE_SHOTS) return;
        const double took = since(clock, s.front()) / 1000.0, least = (RATE_SHOTS - 1) * wait / RATE_MORE; m.came_to(N_RATE, least / std::max(took, 0.01)); if (took < 0) { s.clear(); return; } if (took > least) { s.erase(s.begin()); return; }
        s.clear(); if (++m.rates[type] < RATE_TIMES) return;
        char k[12]; snprintf(k, sizeof k, "%02X", (unsigned)type); saw(m, RATE, 10 * (RATE_SHOTS - 1) / std::max(took, 0.1), 10 * RATE_MORE / wait, k); m.found[RATE].times = std::max(m.found[RATE].times, (uint32_t)m.rates[type]);
    }
    void died(uint32_t victim, uint32_t by)      /* told several times over, by the one it happened to */
    {
        wrecks_at(victim); Man* v = victim < MOST ? man[victim].get() : nullptr; if (v) { if (now - v->killed_at < 4) return; v->killed_at = now; v->dead = true; v->looks = 0; v->hurts = 0; v->still(); v->road(); }
        if (by < MOST && by != victim) if (Man* m = man[by].get()) m->blown++;
    }
    void took(uint32_t place, uint32_t number)
    {
        Man* m = place < MOST ? man[place].get() : nullptr; if (!m) return; for (int i = 0; i < 4; i++) if (m->item[i] == (int)number && now - m->item_at[i] < 3) return;      /* asked for, and then given */
        m->item[m->items & 3] = (int)number; m->item_at[m->items++ & 3] = now; const Item k = w.item[number & 255u];
        full(*m);
        if (k == HEALTH) { m->credits++; m->credit_at = now; } else if (k == FUEL) { m->fills++; m->fuel = 1; } else { m->picks++; m->load = std::min(LOAD, m->load + PICKUP); }      /* one we do not know may be a weapon */
    }
    void message(int client, uint32_t clock, const uint8_t* b)
    {
        switch (b[0]) {
        case 0x04: {
            Man* m = own(client, b[1] >> 3); if (!m) return; if (b[2] & 0x80) { m->any = false; m->looks = 0; m->hurts = 0; m->road(); return; }      /* the computer drives (his bot while he watches): nothing of it is his */
            const uint32_t what = be16(b + 2), n = b[1] & 7u, h = be16(b + 0x1C);
            m->seen = now; if (((m->car - 900u) ^ what) & 31u) { m->any = false; m->looks = 0; m->hurts = 0; m->road(); return; }
            share(*m, clock, h >> 6, h & 1u, b[0x1E] & 0x80u, (int)(what >> 5 & 31u)); if (m->dead) return;
            moved(*m, clock, s16(b + 0xA) * 0.25, s16(b + 0xC) * 0.25, std::hypot(s16(b + 4), s16(b + 6)) / 32, n && (b[0x22 + 5 * (n - 1) + 4] & 1u)); return; }
        case 0x28: {
            const uint32_t v = be16(b + 2), shooter = v & 31u; Man* m = own(client, v >> 11); const float d = bef(b + 4); if (!m || (v & 0x40u) || !(d > 0 && d < 5000)) return;
            m->taken += d; m->still(); if (shooter < MOST && man[shooter]) man[shooter]->dealt += d;
            const int type = b[1]; if (m->dead || !m->any || !w.full_hits || m->whole <= 0 || since(clock, m->born) < (int32_t)YOUNG || type == 0x0D || type == 0x7E || type == 0x3F || type == 0x42 || type == 0x28 || type == 0x19 || m->car == 909 || m->car == 911) return;
            if (shooter >= MOST || shooter == (uint32_t)m->place || w.at[shooter].kind == NOBODY || (w.teams && w.at[shooter].side == m->side) || d / m->whole < GOD_LEAST) return;
            if (m->hurts < 24) m->hurt[m->hurts++] = { clock, std::min(d / m->whole, 1.0f) }; return; }
        case 0x02: { const uint32_t v = be16(b + 2); if (own(client, v >> 11) || !man[v >> 11]) died(v >> 11, v >> 6 & 31u); return; }
        case 0x53: { const uint32_t v = b[1] >> 3; if (own(client, v)) died(v, be16(b + 2) >> 11); else if (!man[v]) wrecks_at(v); return; }
        case 0x11: { const uint32_t v = be16(b + 6); if (v & 11u) took(v >> 11, b[1]); return; }
        case 0x16: { const uint32_t v = be32(b + 0x18); const int type = (int)(v >> 12 & 255u); if (type == FREEZE) freezes++; if (type == TAXI || type == TAXI_LESS) helps((int)(v >> 27), client, 1); if (Man* m = own(client, v >> 27); m && m->any && !m->dead) { const uint32_t t = b[1] & 0x3Fu; if (t < 16) m->from[t].aimed = now; fired(*m, type, clock); } return; }      /* 16 there is nobody, or the 17th place. any: his own words about his car say that he drives it, and the one the title's table gives him */
        }
    }
};

Core::Core() : d(new In) {}
Core::~Core() = default;

void Core::begin(double now) { d.reset(new In); d->on = true; d->began = d->now = now; }

void Core::world(const World& w, double now)
{
    In& I = *d; if (!I.on || !w.runs) { I.w.runs = false; return; }
    if (!I.w.runs) for (int p = 0; p < MOST; p++) { I.line[p].mark = false; I.line[p].quick = 0; I.line[p].gain = I.line[p].span = 0; if (auto& m = I.man[p]) m->broken(), m->still(), m->any = false; }      /* nothing was heard for a while: what came before does not go on */
    I.now = now;
    for (int p = 0; p < MOST; p++) { if (w.at[p].deaths > I.w.at[p].deaths && w.at[p].client == I.w.at[p].client) I.wrecks_at(p); if (w.at[p].there) I.last_x[p] = w.at[p].x, I.last_y[p] = w.at[p].y, I.placed[p] = true; }      /* the place first of where he was: he may be back already */
    I.w = w; for (const Place& p : w.at) if (p.flies && p.kind != NOBODY) I.flew = now;
    /* When the host goes, or somebody comes back into the match, one of the others gets the computer's cars, and the title's tables then call each of them his: he drives one of them. Not a machine is: whoever was a person here before, and
     * who comes in for a bot, alone (or as two at one PC). */
    int has[MOST] = {}; for (const Place& p : w.at) if (p.kind == PERSON && p.client >= 0 && p.client < MOST) has[p.client]++;
    for (int p = 0; p < MOST; p++) {
        Place& a = I.w.at[p]; if (a.kind == BOT) I.was_bot[p] = true; if (a.kind != PERSON || a.client < 0 || a.client >= MOST) continue;
        const int n = has[a.client]; const Man* const m = I.man[p].get(); if ((I.was_bot[p] && n > 1) || (n > 2 && !(m && m->client == a.client) && p != w.me)) { I.was_bot[p] = true; a.kind = BOT; a.name[0] = 0; } else I.was_bot[p] = false; }
    for (int p = 0; p < MOST; p++) {
        const Place& a = I.w.at[p]; auto& m = I.man[p]; const bool his = a.kind == PERSON && a.client >= 0 && a.client < MOST && a.client != w.client && p != w.me; const std::string name = a.name;
        if (m && (!his || a.client != m->client || (!name.empty() && !m->name.empty() && !same(name, m->name)))) I.leave(p);
        if (!his) continue;
        if (!m) { bool more = false; for (const auto& o : I.man) more |= o && o->client == a.client; if (!more) I.line[a.client] = {}; m = std::make_unique<Man>(); I.silent[p] = false; m->place = p; m->client = a.client; m->came = m->seen = now; }
        if (!name.empty()) m->name = name;
        if (m->car != a.car) { m->car = a.car; m->any = false; m->looks = 0; m->hurts = 0; m->road(); }
        m->whole = a.whole; m->top = a.top; m->fast = a.fast; m->tank = a.tank; m->side = a.side; m->score = a.score; m->kills = a.kills; m->deaths = a.deaths; if (a.safe) m->still(); I.passes(*m); }
    I.hush();
}

void Core::packet(int c, const uint8_t* p, uint32_t len, double now)
{
    In& I = *d; if (!I.on || !I.w.runs || c < 0 || c >= MOST || c == I.w.client || len < 12 || p[0] != 1) return;
    I.now = now; Line& l = I.line[c]; const uint32_t no = be32(p) & 0x3FFFu, clock = be32(p + 4);
    const auto anew = [&] { l.mark = false; l.quick = 0; l.gain = l.span = 0; for (auto& m : I.man) if (m && m->client == c) m->broken(); };
    if (l.any && now - l.at > 5 && ((no - l.no) & 0x3FFFu) >= 0x2000u) { l.any = false; anew(); }      /* he counts anew, and his clock may be another one */
    if (l.any) {
        const uint32_t step = (no - l.no) & 0x3FFFu; if (!step || step >= 0x2000u) return;
        const double d_his = since(clock, l.clock) / 1000.0, d_mine = now - l.at; l.missed += std::min(step - 1, 500u); if (d_mine > 1) l.away += d_mine - 1;
        if (d_his < 0 || std::fabs(d_his - d_mine) > 8) anew(); }
    l.any = true; l.no = no; l.clock = clock; l.at = now; l.got++;
    for (uint32_t at = 0, n = 0; at + 4 <= len && n < 402; n++) {
        const uint8_t* b = p + at; const uint32_t code = b[0]; if (!code) break;
        uint32_t size = I.w.size[code]; if (code == 0x04u) size = ((b[1] & 7u) * 5 + 0x25u) & ~3u; else if (code == 0x3Du) size = (b[2] * 5u + 0x25u) & ~3u; else if (code == 0x5Fu) size = (be16(b + 2) + 8) & ~3u;
        if (!size || size > len - at) break;
        constexpr struct { uint8_t code, least; } T[] = { { 0x02, 4 }, { 0x04, 0x24 }, { 0x11, 8 }, { 0x16, 0x20 }, { 0x28, 8 }, { 0x53, 8 } }; for (const auto& t : T) if (t.code == code && size >= t.least) I.message(c, clock, b);
        at += size; }
}

void Core::hit(int place, int by, float points, double now)
{
    In& I = *d; Man* m = I.on && I.w.runs && place >= 0 && place < MOST ? I.man[place].get() : nullptr; if (!m || by < 0 || by >= MOST || by == place || !m->any || m->dead || !m->looks || m->whole <= 0 || !(points > 0 && points < 5000)) return;
    I.now = now; const double s = std::min(points / m->whole, 1.0f); const Line& l = I.line[m->client]; const Look& last = m->look[(m->looks - 1) % 64];
    if (now - l.at > 1 || !I.w.at[place].line || I.w.at[place].safe) { m->still(); return; }
    if (s < STONE_LEAST || now - m->born_at < 6 || last.shield || !I.w.full_hits || I.w.at[by].kind == NOBODY || I.w.at[by].kind == WATCHER || (I.w.teams && I.w.at[by].side == m->side) || m->car == 909 || m->car == 911 || now - m->stone_last < STONE_STEP) return;
    if (!m->stones) m->stone_first = now; m->stones++; m->stone += s; m->stone_last = now; m->came_to(N_BLOCKED, std::min({ (double)m->stones / STONE_TIMES, m->stone / STONE_SUM, (now - m->stone_first) / STONE_TIME })); From& f = m->from[by]; if (!f.n++) f.first = now; f.last = now; f.sum += s;
    if (m->stones < STONE_TIMES || m->stone < STONE_SUM || now - m->stone_first < STONE_TIME) return;
    int n = 0; double sum = 0; int times = 0;
    for (int i = 0; i < MOST; i++) { const From& x = m->from[i]; const Place& p = I.w.at[i]; if (x.n >= STONE_EACH && x.sum >= STONE_ONE && x.last - x.first >= STONE_SPREAD && ((p.kind == BOT && p.client < 0) || p.client == I.w.host || i == I.w.me || x.aimed - x.first >= STONE_HEARD)) n++, sum += x.sum, times += x.n; }
    if (n < STONE_BY || sum < STONE_SUM || times < STONE_TIMES) return;
    I.saw(*m, GOD, 100 * sum, 100, "blocked"); m->found[GOD].times = std::max(m->found[GOD].times, (uint32_t)times);
}

void Core::laid(int place, int type, double now)
{
    In& I = *d; if (!I.on || !I.w.runs || place >= MOST || (type != TAXI && type != TAXI_LESS)) return;
    if (place >= 0 && (I.man[place] || (I.w.at[place].kind == BOT && I.w.host >= 0 && I.w.host != I.w.client))) return;      /* another PC's: its own word tells of it */
    I.now = now; I.helps(place, -1, 1);
}

void Core::frame(double now, uint32_t clock)
{
    In& I = *d; if (!I.on || !I.w.runs) return;
    I.now = now; const double t = now - I.mark_at; if (I.marked && t < CLOCK_EVERY) return;
    const bool straight = I.marked && t < 2 * CLOCK_EVERY && std::fabs(since(clock, I.mark_clock) / 1000.0 / t - 1) < CLOCK_MINE; int quick = 0; double by[MOST] = {}, over[MOST] = {};
    for (int c = 0; c < MOST; c++) {
        Line& l = I.line[c]; const bool fresh = l.any && now - l.at < 0.5; if (fresh && l.mark && l.at - l.mark_at > CLOCK_EVERY / 2) { over[c] = l.at - l.mark_at; by[c] = since(l.clock, l.mark_clock) / 1000.0 / over[c]; quick += by[c] >= CLOCK_QUICK; if (straight) for (auto& m : I.man) if (m && m->client == c) m->came_to(N_CLOCK, by[c] / CLOCK_QUICK); }
        l.mark = fresh; l.mark_at = l.at; l.mark_clock = l.clock; }
    for (int c = 0; c < MOST; c++) {
        Line& l = I.line[c]; if (!straight || quick != 1 || by[c] < CLOCK_QUICK) { l.quick = 0; l.gain = l.span = 0; continue; }      /* two at once: it is not their clocks */
        l.quick++; l.gain += by[c] * over[c]; l.span += over[c]; if (l.quick < CLOCK_TIMES || l.gain / l.span < CLOCK_MEAN) continue;
        for (auto& m : I.man) if (m && m->client == c) I.saw(*m, SPEED, 100 * l.gain / l.span, 100 * CLOCK_QUICK, "clock"); }
    I.marked = true; I.mark_at = now; I.mark_clock = clock;
}

int Core::found() const { int n = 0; const auto of = [&](const std::unique_ptr<Man>& m) { if (m) for (const Found& f : m->found) n += f.times > 0; }; for (const auto& m : d->man) of(m); for (const auto& m : d->gone) of(m); return n; }

std::string Core::nearest() const
{
    static const char* const W[NEARS] = { "hits", "blocked", "heal", "speed", "clock", "rounds", "freeze", "rate", "turbo" }; std::string s;
    const auto of = [&](const Man& m, int n) { s += "near " + std::to_string(n); for (int k = 0; k < NEARS; k++) { char b[24]; snprintf(b, sizeof b, " %s %.2f", W[k], m.near[k]); s += b; } s += " car " + std::to_string(m.car) + " seen " + num(m.seen - m.came) + " shots " + std::to_string(m.rounds) + "\n"; };
    for (const auto& m : d->man) if (m) of(*m, m->place); for (const auto& m : d->gone) if (m) of(*m, 100 + m->place); return s;
}

std::string Core::news()
{
    std::string s; for (auto& m : d->man) if (m) for (int k = 0; k < WORDS; k++) { Found& f = m->found[k]; if (!f.times || f.told) continue; f.told = true; s += "place " + std::to_string(m->place) + ": " + WORD[k] + (f.more.empty() ? "" : " (" + f.more + ")") + ", " + num(f.worst) + " where " + num(f.allowed) + " is the most; "; }
    return s;
}

std::string Core::text(const char* id, int mode, int map, double seconds, double first, const char* end, const char* name) const
{
    const In& I = *d; struct Row { int n; const Man* m; const Found* f[WORDS]; }; std::vector<Row> all; int k = 0;
    for (const auto& m : I.man) if (m) { I.note(*m); Row r{ m->place, m.get(), {} }; for (int i = 0; i < WORDS; i++) r.f[i] = m->found[i].times ? &m->found[i] : nullptr; all.push_back(r); }
    for (size_t i = I.gone.size(); i-- > 0;) {      /* the last one first: somebody who has come back is one person */
        const Man& m = *I.gone[i]; if (m.name.empty()) continue; Row* to = nullptr; for (auto& r : all) if (same(r.m->name, m.name)) to = &r;
        if (!to) { all.push_back({ 100 * ++k + m.place, &m, {} }); to = &all.back(); }
        for (int j = 0; j < WORDS; j++) if (m.found[j].times && !to->f[j]) to->f[j] = &m.found[j]; }
    const auto weight = [](const Row& r) { int n = r.n < 100 ? 1 : 0; for (const Found* f : r.f) n += f ? 2 : 0; return n; }; std::stable_sort(all.begin(), all.end(), [&](const Row& a, const Row& b) { return weight(a) > weight(b); }); if (all.size() > 23) all.resize(23);
    std::string s = "report 1\nmatch " + std::string(id) + " mode " + std::to_string(mode) + " map " + std::to_string(map) + " seconds " + num(first + seconds) + " places " + [&] { int n = 0; for (const auto& p : I.w.at) n += p.kind == PERSON || p.kind == BOT; return std::to_string(n); }() + " end " + end + " from " + num(first) + "\n";
    const auto row = [&](int n, const char* who, int car, int score, unsigned kills, unsigned deaths, double dealt, double taken, const std::string& nm) { char b[200]; snprintf(b, sizeof b, "row %d %s car %d score %d kills %u deaths %u dealt %.0f taken %.0f name ", n, who, car, score, kills, deaths, std::min(dealt, 9e5), std::min(taken, 9e5)); s += b + plain(nm) + "\n"; };
    { const bool drives = I.w.me >= 0 && I.w.me < MOST && I.w.at[I.w.me].kind == PERSON; const Place p = drives ? I.w.at[I.w.me] : Place(); row(drives ? I.w.me : 99, "me", p.car, p.score, p.kills, p.deaths, 0, 0, name); }
    for (const Row& r : all) row(r.n, "person", r.m->car, r.m->score, r.m->kills, r.m->deaths, r.m->dealt, r.m->taken, r.m->name);
    int rows = 1 + (int)all.size(); for (int p = 0; p < MOST && rows < 24; p++) if (I.w.at[p].kind == BOT) { row(p, "bot", I.w.at[p].car, I.w.at[p].score, I.w.at[p].kills, I.w.at[p].deaths, 0, 0, "bot"); rows++; }
    int lines = 0; for (const Row& r : all) for (int j = 0; j < WORDS && lines < 32; j++) if (const Found* f = r.f[j]) {
        s += "saw " + std::to_string(r.n) + " " + WORD[j] + " times " + std::to_string(std::min(f->times, 99999u)) + " worst " + num(f->worst) + " allowed " + num(f->allowed) + " at " + num(first + f->at) + (f->more.empty() ? "" : " " + f->more) + "\n"; lines++; }
    for (const Row& r : all) {      /* too little seen of him to say that he has done nothing */
        bool any = false; for (const Found* f : r.f) any |= f != nullptr; if (any) continue; const Man& m = *r.m; const double t = m.seen - m.came, n = m.got + m.missed;
        if (t < 30 || n < 200 || m.missed > 0.15 * n || m.away > 0.1 * t) s += "blind " + std::to_string(r.n) + "\n"; }
    return s;
}
}   // namespace tm_report
