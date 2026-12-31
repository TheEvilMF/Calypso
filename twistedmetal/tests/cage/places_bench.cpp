// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE online, the places without the game: several PCs, each with its own picture of the others (delay, jitter, loss), many deaths at the same moment. Plays the title's own countdown (0046D920) around our choice (src/tm_cage_pick.h):
 *   0.5 s before the end a person's PC chooses a number and its time and says both in every picture; at the end it looks whether another driver has the same number and an earlier time within 1000 ms: then it begins the half second again. A computer driver gets his
 *   number from the host when he dies. Right before a car is set down our guard looks whether somebody stands there (00066E68).
 * Wrong is: two cars set down at one place within 0.35 s (before one can know of the other), or a car set down closer than a car's length to another. Also checked: the table of tm_cage_points.h. */
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <deque>
#include <random>
#include <algorithm>
#include "../../src/tm_cage_pick.h"
#include "../../src/tm_cage_points.h"
using namespace tm_cage_pick;
static std::mt19937 rnd(7); static double u() { return std::uniform_real_distribution<double>(0, 1)(rnd); }
struct Result { int down = 0, same = 0, touch = 0, again = 0, late = 0, chosen = 0; double nearest = 1e9, sum = 0, longest = 0; };
struct World {
    static constexpr int D = 18; static constexpr double DT = 1 / 60.0;
    struct Msg { double at; int who; Car c; };
    struct Pc { Car car[D]; std::deque<Msg> in; }; std::vector<Pc> pc; int owner[D]; double left[D]; bool chose[D]; double died[D], gx[D], gy[D]; double t = 5, delay, loss; const TmCageMap* map; int area; Spot spot[18]; Result r; struct Put { double at; int k, who; }; std::vector<Put> put; bool title;
    void ring(int a) { area = a; for (int k = 0; k < 18; k++) { const TmCagePoint& p = map->point[map->place[a][k] - map->own]; spot[k] = { p.x, p.y, p.z }; } }
    World(const TmCageMap& m, int people, double de, double lo, bool ti) : delay(de), loss(lo), map(&m), title(ti) {
        ring(0); pc.resize(people); for (int i = 0; i < D; i++) { owner[i] = i < people ? i : 0; left[i] = -1; chose[i] = false; died[i] = 0; Car c; c.drives = true; c.x = spot[i].x; c.y = spot[i].y; c.z = spot[i].z; c.number = i; c.stamp = 0; for (Pc& p : pc) p.car[i] = c; aim(i); } }
    void aim(int i) { const int k = (int)(u() * 18) % 18; gx[i] = spot[k].x + (u() - .5) * 60; gy[i] = spot[k].y + (u() - .5) * 60; }
    uint32_t now() { return (uint32_t)(t * 1000) + 100000; }
    void tell(int i) { for (int p = 0; p < (int)pc.size(); p++) if (p != owner[i] && u() >= loss) pc[p].in.push_back({ t + delay * (.7 + .6 * u()), i, pc[owner[i]].car[i] }); }
    void die(int i, double wait) { Car& c = pc[owner[i]].car[i]; if (!c.drives) return; c.drives = false; c.waits = true; died[i] = t; left[i] = wait; chose[i] = false; if (i >= (int)pc.size()) choose(i); tell(i); }
    int theirs(const Car* c, int me) {      /* the title's own way: the first place with more than 400 ft around it from the last one on, else the farthest */
        int best = 0; float d = 0; for (int n = 0, k = c[me].number; n < 18; n++, k = (k + 1) % 18) { const float e = room(spot[k], c, D, me); if (e > d) { d = e; best = k; if (d > 400) break; } } return best; }
    void choose(int i) { Car* c = pc[owner[i]].car; c[i].number = title ? theirs(c, i) : pick(spot, c, D, i, now(), c[i].number); c[i].stamp = now(); chose[i] = true; r.chosen++; }
    void step() {
        t += DT; for (Pc& p : pc) for (size_t k = 0; k < p.in.size();) if (p.in[k].at <= t) { p.car[p.in[k].who] = p.in[k].c; p.in.erase(p.in.begin() + k); } else k++;
        for (int i = 0; i < D; i++) { Car* const c = pc[owner[i]].car; Car& me = c[i]; const bool person = i < (int)pc.size();
            if (me.drives) { const double x = gx[i] - me.x, y = gy[i] - me.y, l = std::hypot(x, y); if (l < 20) aim(i); else { me.x += (float)(x / l * 90 * DT); me.y += (float)(y / l * 90 * DT); } }
            else if (left[i] >= 0) { left[i] -= DT; if (person && left[i] <= .5 && !chose[i]) choose(i);
                if (left[i] <= 0) { bool back = false; if (person) for (int o = 0; o < D; o++) if (o != i && c[o].number == me.number && c[o].stamp <= me.stamp && me.stamp - c[o].stamp < 1000) back = true;
                    if (back) { r.again++; left[i] = .5; choose(i); } else down(i); } }
            if (fmod(t, .05) < DT || !me.drives) tell(i); } }
    void down(int i) {
        Car* const c = pc[owner[i]].car; Car& me = c[i]; if (!title && room(spot[me.number], c, D, i) < TOUCHES) { r.late++; me.number = pick(spot, c, D, i, now(), me.number); me.stamp = now(); }
        double d = 1e9; for (int o = 0; o < D; o++) if (o != i && pc[owner[o]].car[o].drives) d = std::min(d, (double)from(spot[me.number], pc[owner[o]].car[o]));      /* where the others really are */
        r.down++; r.nearest = std::min(r.nearest, d); r.sum += std::min(d, 2000.0); if (d < 16) r.touch++; for (const Put& p : put) if (p.k == me.number && p.who != i && t - p.at < .35) r.same++; put.push_back({ t, me.number, i }); r.longest = std::max(r.longest, t - died[i]);
        me.x = spot[me.number].x; me.y = spot[me.number].y; me.z = spot[me.number].z; me.drives = true; me.waits = false; left[i] = -1; aim(i); } };
int main()
{
    int wrong = 0;
    for (const TmCageMap& m : TM_CAGE_MAP) { double least = 1e9; for (uint32_t a = 0; a < m.areas; a++) for (int i = 0; i < 18; i++) for (int j = 0; j < i; j++) { const TmCagePoint &p = m.point[m.place[a][i] - m.own], &q = m.point[m.place[a][j] - m.own]; least = std::min(least, (double)std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z))); }
        printf("level %u: %u + %u points, %u areas, the closest two places of one area %.0f ft apart\n", m.level, m.own, m.points, m.areas, least); if (least < 59.5 || m.own + m.points > 1536) wrong++; }
    printf("%-9s %-6s %-8s %-10s | %6s %9s %9s %8s %8s %8s %8s\n", "choice", "PCs", "delay", "together", "down", "same", "touches", "again", "guard", "nearest", "middle");
    for (int title = 1; title >= 0; title--) for (int people : { 2, 4, 18 }) for (double delay : { .03, .1, .25 }) for (int many : { 2, 4, 9 }) {
        Result all; for (const TmCageMap& m : TM_CAGE_MAP) for (int game = 0; game < 4; game++) { World w(m, people, delay, .02, title); for (int round = 0; round < 24; round++) { if (round % 3 == 2) w.ring((w.area + 1 + (int)(u() * 3)) % (int)m.areas);      /* the ring moves, some wait at that moment */
                std::vector<int> who(18); for (int i = 0; i < 18; i++) who[i] = i; std::shuffle(who.begin(), who.end(), rnd); if (people > 1 && round % 2) { std::swap(who[0], *std::find(who.begin(), who.end(), 0)); std::swap(who[1], *std::find(who.begin(), who.end(), 1)); }      /* two people of two PCs in every second round */
                const double spread = round % 4 < 2 ? 0 : 1; std::vector<double> when(many); for (double& x : when) x = w.t + spread * u(); const double end = w.t + 9; while (w.t < end) { for (int k = 0; k < many; k++) if (when[k] >= 0 && w.t >= when[k]) { w.die(who[k], 5); when[k] = -1; } w.step(); } }
            const Result& r = w.r; all.down += r.down; all.same += r.same; all.touch += r.touch; all.again += r.again; all.late += r.late; all.nearest = std::min(all.nearest, r.nearest); all.sum += r.sum; all.longest = std::max(all.longest, r.longest); }
        printf("%-9s %-6d %3.0f ms   %-10d | %6d %9d %9d %8d %8d %5.0f ft %5.0f ft, longest wait %.1f s\n", title ? "title's" : "ours", people, delay * 1000, many, all.down, all.same, all.touch, all.again, all.late, all.nearest, all.sum / all.down, all.longest); if (!title && (all.same || all.touch > all.down / 200)) wrong++; }
    printf(wrong ? "\n%d WRONG\n" : "\nALL RIGHT\n", wrong); return wrong != 0;
}
