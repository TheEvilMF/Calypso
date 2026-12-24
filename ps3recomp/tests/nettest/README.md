# Online play, tried out on one PC

The real server, the real client code (`np_vlan.c`, `np_path.c`, and `sysNet.c` where it matters) in players without a
game, and in between a program that plays the routers and the internet lines of all of them. No second PC, no router and
no real network is touched: everything stays on 127.0.0.0/8.

    .\build.bat                     simulator, reference player, players, server (or one of: sim server ref player sys)
    python run_scenarios.py         everything, about 20 minutes; exit code = how many checks failed
    python run_scenarios.py --list  what there is
    python run_scenarios.py pairs line_cut          only these
    python run_scenarios.py own_delay --times 5     something about time: several times (--busy: with every processor at work)
    python run_scenarios.py chaos --times 5         something rare: each time something else goes wrong
    python faults.py                would all this notice a mistake? Plants 34 of them, one after the other; about 50 minutes
    python run_scenarios.py --hold "full" "sym" "sym"      no scenario: three houses for copies of the game itself (below)

Each check is one line, PASS or FAIL, with what was measured. What every program said is in `runs/nettest/<scenario>/`
(`server.txt`, `sim.txt`, `p1.txt` ...), what every player counted in `players.json` there, all results in
`runs/nettest/results.json`.

The delays need a quiet PC. Simulator and players notice when Windows did not let them run for a while; what failed at
such a moment is tried again, twice at most, and the output says so (AGAIN). `own_delay` and `sixteen` also measure what
Windows needs just then to wake a thread that has nothing to do with us. Under 2 ms at worst: the PC is quiet, and our own
part must be under 1 ms on average and 3 ms at worst. Otherwise single late packets say nothing, and most of them count
(95 %, in `sixteen` 99), on top of what Windows needs. `--loose` makes all limits on time five times wider. A second copy
at the same time works (it writes to `runs/nettest_2`), but both then measure longer delays. The programs in `build/` may
be built anew during a run: it works with copies.

## The parts

**sim/** (`natsim`, Rust): one *house* per player. It has its own address (127.0.1.n, seen by the server for UDP and for
TCP), a kind of router and a line.

| router | who gets in from outside |
|---|---|
| `open` | everybody (no router) |
| `full` | everybody, once the PC has sent something |
| `addr` | addresses the PC has sent to |
| `port` | address and port the PC has sent to: the usual router at home |
| `sym` | the same, and the outside port is another one for everybody the PC sends to: mobile internet, some companies |
| `door=same`, `door=+n` | a port opened in the router (UPnP, NAT-PMP, PCP), outside port = own port (+ n) |
| `ports=random` | the outside port is not the PC's own |
| `hairpin=1` | two PCs of one house reach each other at the address outside, too |
| `apart=1` | two PCs of one house do not see each other: homes behind one provider's router, a guest network |
| `wall=1` | Windows' own firewall without a rule for the game, behind any of these |

The line has `delay jitter loss up down burst reorder late dup corrupt kbit queue`; while it runs a line can be cut
(`cut`), a house can be gone (`gone`, `back`), a router can start anew (`newport`), an address can change (`newip`). The
connection to the server breaks then as a real one does: the player notices when he next sends something, or after 12 s
of a dead line, and the server hears nothing at all. All commands are at the top of `sim/src/main.rs`. Its delays are
right to a quarter of a millisecond on average. By hand:

    natsim "server 127.0.0.1:36100 delay=10" "house 1 port delay=20" "house 2 sym delay=30"
    ok
    ok via 127.0.0.1:50001 tcp 127.0.0.1:50002 address 127.0.1.1
    ok via 127.0.0.1:50003 tcp 127.0.0.1:50004 address 127.0.1.2

and a player in house 1 gets `PS3_NET_VIA=127.0.0.1:50001 PS3_NET_LAN=127.0.0.1:50002 PS3_NET_BIND=127.0.1.1`.

**The game itself in such houses:** `run_scenarios.py --hold "full" "sym delay=30" "sym"` starts server and simulator,
prints for each house what the copy in it needs in its environment, and then takes orders for the simulator (`cut 2 3000`,
`newport 3`; `end`). It ends when it is ended, after two hours at the latest. The real router of this house is left alone:
`np_portmap.c` asks nobody for a door when `PS3_NET_VIA` is set, and `PS3_NET_DOOR=0` is in what is printed as well.

**player.c** behaves like the game's own network code: looks for games with the title's own packet every 0.5 s, says what its
game is when np_vlan.c asks for it (from there the server's list has it), then sends to every other one 15.6 times a
second on port 10029 (host 400 to 820 bytes, the others 80 to 220), and keeps count of every packet: lost, late, twice,
damaged, for somebody else, and how long it took. It takes orders on its standard input and prints JSON; the head of the
file lists them. `player_sys.exe` is the same through `sysNet.c`, the way the title goes. Who starts one by hand: its
`[vlan]` lines (stderr) must not go straight into a file. The network's own thread writes them, and while the disk stands
still no packet comes in. Between the game and the disk is `ps3_stdio.c`, here a pipe.

**ref/** is a small second implementation of client and server, written from the description of the protocol, not from the
code. It shows whether a failure is the rig's or the code's, and `interop` puts both into one match.

    python run_scenarios.py --player build/ref_player.exe --server ref/ref_server.py pairs

**faults.py** plants one mistake at a time into a copy of the client or of the server and runs the scenario that has to
notice it. When the code changes and a line is not found any more, it says so (NOT PLANTED; `--check` looks for all of them
in a second): correct it there. Who adds a check adds a fault that makes it fail.

## What it does not show

- IPv6 behind routers: the simulator only knows IPv4. `ipv6` lets two players find each other on ::1, without one.
- The part that opens the door in a real router (`np_portmap.c`) has tests of its own; here a small stub says "open".
- What the game does with all this. `player.c` tells the network who the host is (`np_vlan_set_host`), and so do the
  scenarios in which packets go through the host; the game has to do that, too, or nobody passes anything on.
- Only the way up of a line has a limited rate, not the way down.
- Real routers do things nobody wrote down. The kinds above are those of RFC 4787 and 5128.
- A program that listens on 0.0.0.0 makes Windows ask about its firewall. Nothing here does.
