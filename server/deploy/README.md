# calypso-server on the box

It shows the players to each other and brings them together; the matches themselves run directly between the players. So
it needs little: a few MB of memory, hardly any processor, one port (36100, TCP **and** UDP). On disk it keeps who is
banned and, once names are switched on, **the register of names: the one thing here that cannot be made again** (see "Names").
If it stops, running matches go on, and the players come back to it by themselves within seconds after it starts again.

`BOX` below stands for the box as you type it for ssh (`user@address`). The box needs Docker with `docker compose`.

## Install

1. On the box, a folder for it:

       ssh BOX
       sudo mkdir -p /opt/calypso-server && sudo chown $USER /opt/calypso-server

2. The program, one of two ways (and the same way again for every update).

   **Built here.** What runs on the box is the very file that was built from the tested sources, 0.9 MB, and the box has
   nothing to compile. Rust needs `rustup target add x86_64-unknown-linux-musl` once. The first line runs all the tests
   as a Linux program in WSL and can be left out where there is no WSL (`cargo test --release` then tests on Windows):

       cd server
       cargo --config deploy/wsl.toml test --release --locked --target x86_64-unknown-linux-musl
       cargo build --release --locked --target x86_64-unknown-linux-musl
       scp -r .dockerignore deploy target/x86_64-unknown-linux-musl/release/calypso-server BOX:/opt/calypso-server/
       ssh BOX "echo CALYPSO_DOCKERFILE=deploy/Dockerfile.ready > /opt/calypso-server/deploy/.env"

   The scripts in `deploy` need Unix line ends on the box. A checkout on Windows may have others; this makes a folder with
   the right ones, and `deploy` and `.dockerignore` are then taken from there:

       mkdir -p target/upload && git -c core.autocrlf=false archive HEAD deploy .dockerignore | tar -x -C target/upload

   (To have it built on the box again some day, delete that `.env` there.)

   **Built on the box.** It takes a few minutes and about 2 GB of disk there (most of it can be deleted afterwards, see
   the end). It tests first, and if a test fails nothing is replaced:

       cd server
       scp -r Cargo.toml Cargo.lock .dockerignore src deploy BOX:/opt/calypso-server/

3. On the box, the version of the game that may play. It must be exactly the one the game says (`TM_VERSION` in
   `twistedmetal/src/tm_version.h`):

       cd /opt/calypso-server/deploy
       mkdir -p etc keep && sudo chown 65534:65534 keep && sudo chmod 700 keep
       [ -e etc/version ] || echo "1.1.0" > etc/version
       [ -e etc/banned ] || echo "# who is kept out" > etc/banned

4. The port, for both kinds of traffic. If the firewall in OVH's control panel is switched on, it needs the same two rules.

       sudo ufw allow 36100/tcp comment calypso-server
       sudo ufw allow 36100/udp comment calypso-server

5. Start it:

       docker compose up -d --build

6. Does it work? On the box: `docker compose ps` says `healthy` after a minute. From this PC, the way a player comes, in
   the folder of step 2 (`cargo build --release` makes the program if it is not there):

       ./target/release/calypso-server.exe --check ADDRESS-OF-THE-BOX

   It should say `answers: TCP .. ms, UDP too (you are ..)`. "UDP does not" means that the second firewall rule is missing.

7. Tell the games. To try it with a few people first, its address goes into the field "Server" in the launcher's
   settings, page Online (without the launcher: `PS3_NET_ONLINE=1` and `PS3_NET_LAN=ADDRESS`). For everybody it goes into
   `OnlineServer` in `launcher/Services/Paths.cs`, and the launcher built with that is the one the players get.

   A name is better there than a number: then the server can move without a new launcher. If the name also has an IPv6
   address (an AAAA record), players use both; then the check above should work with the IPv6 address of the box as well.

## A new version of the game

Only the file changes, nothing is restarted. It counts from the next second on:

    echo "1.2.0" > /opt/calypso-server/deploy/etc/version

Whoever comes with another version is told which one is wanted. Players who are in a match with the old one can finish
it; they and the players with the new one do not see each other. So: publish the new version first, then change the file.

## Keep somebody out

With the window "Calypso Bans" (`tools/ban_app`), or by hand on the box. Nothing is restarted, it counts from the next
second on:

    cd /opt/calypso-server/deploy
    sh bans.sh show                                       who is on, who is banned, who tried with another name
    sh bans.sh ban THE_NAME                               for good
    sh bans.sh ban THE_NAME 86400 "$(echo Why | base64)"  for a day (in seconds), with a reason he gets to read
    sh bans.sh unban THE_NAME

The list is `etc/banned`, one line for each: `NAME UNTIL REASON`, UNTIL in seconds since 1970 or `forever`. A file that is
empty or gone counts as one that is just being written, and changes nothing.

Whoever has that name is put out and does not come in again. A name is changed in a moment, so what he comes with is
kept out as well, whatever name is on it next time:

* **his PC**, for good. From version 1.1.5 of the game on, it says which PC it runs on: up to four numbers made from what
  Windows or Linux and the board call themselves, scrambled one way (`ps3recomp/libs/network/np_pcid.c`), so that they say
  nothing about the PC or its owner. No other player gets to see them;
* **his house** (the public address), until seven days after he was last seen there. An address can be shared by several
  homes, as with some mobile and fibre providers: then they are kept out, too, and `show` has their names. So is a PC that
  came from there, for the same seven days, even if its own address is another one by then.

Whoever was here in the last days is known by that as well, so it does not matter if he has left before he is banned. His
game shows the reason and the time that is left; one before 1.1.5 says that the server cannot be reached. A match that is
running goes on, the server is not in it.

It is no wall: the sources of the game are open, and whoever builds his own can say that he is another PC. With that
**and** another address **and** another name he is a stranger.

What is known of the banned lies in `keep/known`: their addresses, and the numbers of their PCs as the game says them, not
scrambled like those in the register of names. Do not hand it on. Of everybody else nothing is
written down but the name and since when he is on, in `keep/status`, what is in the register of names, and the reports of
matches if they are switched on.

## Names

One PC, one name, for ever: the first time somebody goes online his game asks him for a name, and from then on the server
knows his PC and says what he is called. Games know about this from version 1.1.8 on. It is off until somebody switches it
on, and until then everything is as before 0.5.0:

    cd /opt/calypso-server/deploy
    sh names.sh on 8      on, with up to 8 new names at once from one house (for the first days)
    sh names.sh on        on, with up to 4, and one more every 6 hours: or somebody's own program could take all good names
    sh names.sh off       off again; the register stays as it is

It counts from the next second on. Whoever is connected with a game that knows about names is asked anew who he is: his
connection to the server is made again within seconds, and a match goes on. Order in a release: publish the new version,
change `etc/version`, then names on. The other way round does no harm: games before 1.1.8 go on without names as long as
`etc/version` lets them in.

**The register** lies in `keep`: `names` (a line for each), `names.1` (the one before), `names.day20816` (how it was before
the first change of that day, 30 of them) and `names.salt`. **Never delete `names.salt`**: without it nobody is known any
more, and everybody's name would be free. Make a copy off the box after the first evening and now and then, from a PC:

    ssh BOX "sh /opt/calypso-server/deploy/names.sh save" > names-backup.txt

If the register is damaged, the server takes `names.1` or the newest copy of a day by itself and says so. If there is
nothing it can use, names are off (`NAMES ARE OFF, THE REGISTER CANNOT BE USED`): everybody plays with the name in his
settings, nobody gets a new one, and nothing is written over what is there. Put `names` and `names.salt` back into `keep`
(owner 65534); within a minute they count, nothing is restarted.

**By hand**, for emergencies only:

    sh names.sh show [PART]       who has a name, since when
    sh names.sh move NAME FROM    he has a new PC and took the name FROM there: that PC is NAME now, FROM is free
    sh names.sh free NAME         the name is free, its PC is asked anew
    sh names.sh board NAME        somebody else is greeted with his name: two boards with the same number
    sh names.sh more WHO N        a family or a LAN party needs N more new names now. WHO: their address, or one who is on

The server does it within a second or two and says in the log what came of it. A name that is banned is neither moved nor
freed. With `board` only the first Windows and the first key that are known of NAME stay with him.

What is kept of a player: his name, the day he took it, and hashes of up to four numbers of his PC (board, Windows, Linux,
a key in Calypso's folder), made with this server's salt. They cannot be turned back, a stolen copy opens nobody's name,
and no other player hears of them. It is no wall: whoever builds his own game can invent a PC, but he cannot take a name
that somebody has.

**Thrown out of a room:** the host can throw somebody out. The server remembers it with the room (by his name, without names
by his PC), also when somebody else becomes the host, and forgets it a minute after the room is gone or when it is started
anew. It is in no file and no log.


## Auras and names in colors

A champion can wear a ghost aura on his car, and a name can burn, freeze or drip in everybody's lobby. Both belong to a name
of the register and so to a PC: names have to be on, and only what the server says counts. The page AURA AND NAMES of
Calypso Bans does it, or by hand:

    sh honors.sh show                      who has what, who has his aura on now, who is here, who has a name
    sh honors.sh aura NAME on              and off
    sh honors.sh name NAME fire            or plain two-colors rainbow ice gold toxic electric ghost blood pulse chrome, and off
    sh honors.sh name NAME fire 4 FFF0A0 FF8A10 D01800      with a speed (1 to 5, usual 3) and colors of his own
    sh honors.sh save                      the file, for a copy off the box

The script answers when the server has done it (half a second), and the games of all who are on know it within two seconds,
also in the middle of a match; they need version 1.1.13. An older game never asks, so it is never told, and plays as
before. At most 80 names can have one. Somebody who is banned gets none, but one can take away from him. `names.sh free`
takes them away with the name; with `names.sh move NAME FROM` NAME keeps what he has, or gets what FROM had.

It is in `keep/honors`, text, written like the register: `honors.1` is the one before, `honors.dayN` a copy for each day it
changed on (30 of them), `honors.broken` one that could not be read. Is none of them there or whole, nobody has an honor,
the server runs, and the last 200 orders (`etc/honors_orders`) are carried out again. A server before 0.6.0 does not look
at it: then `show` begins with `honors none`.

## The right files

`etc/files` says which sums the files of a version have: our program, the game's program, the new cars, the data. The
server asks every player's game for its own. `tools/server_files.py` makes the file out of the signed lists of a release;
nobody writes it by hand. `runs/pack17.ps1` prints the whole command at its end.

It is not there: nobody is asked, everything is as before 0.5.0. A version without a part of its own in it: the same. The
server looks at it every second, nothing is restarted. A file that is empty, half written, without its right last line or
made as a trial (`NOT SIGNED` on top) changes nothing: what was said before stays.

    scp server_files_1.1.8.txt BOX:/opt/calypso-server/deploy/etc/files.new
    mv etc/files.new etc/files            on the box, in the folder deploy

The line `must` names the kinds that keep somebody from playing with others when they are not right. All the others are
only watched: the log counts them, nobody is kept out.

    must                                  only watch: so it is at the release of a version
    must exe program cars switches        these four have to be right

* **From watch to must:** first read the log for a day or two. If many have the same other sum of a kind, it is our list
  that lacks one, not theirs: it gets another line of that kind. Then put the kind into `must`, change the number behind
  `END` only if a line was added (it is the number of lines before it), and look at the log again.
* **All of it off:** leave `must` alone in its line.
* `extra` stays watched for good: drivers and overlays bring files of their own.
* A program of our own that plays on this server has its code inside; it needs its line `exe <sum> inside`
  (`server_files.py --own`), before it is used.

In a release the order is: the new server, the release for Windows and Linux, this file, and `etc/version` last.

## Match reports

When an online match ends, every player's game (from 1.1.8 on) can tell the server what it saw. What our own server makes of
that is not on this page: whoever wants to cheat would read it, too. The server built from here does everything else and asks
no game for a report, so `sh bans.sh reports on` changes nothing in it.

## Showcase

A page in the launcher (from 1.1.8 on) where players show their paint jobs: pictures, stars, downloads, comments. It lives
in this server, on the same port, in two threads of its own that give way to the matches. It is closed until somebody
opens it, and the launcher then says kindly that it is closed right now:

    cd /opt/calypso-server/deploy
    sh show.sh on                 open, within a second
    sh show.sh off                closed: whoever is in there hears it. Nothing is lost
    sh show.sh show               what was reported, and the newest
    sh show.sh remove ID [CID]    the paint job is gone for good, its file cannot be uploaded again (CID: only this comment)
    sh show.sh keep ID [CID]      it is all right: what was reported so far is settled

The window "Calypso Bans" does the same on its page Showcase. Switch names on first: without a name of his own everybody
can look, and nobody can share, vote, comment, report or download. Who is banned is kept out of here as well.

* **Limits:** 300 visitors at once, 12 from one house, 10 MB a second for all of them together; a player has at most 30
  paint jobs, 10 new ones and 60 comments a day, and 300 votes, switches and reports a day (30 at once, then one every
  5 seconds, over all his connections together; a restart counts anew); everything together 8 GB, and it takes nothing
  more when the disk has less than 2 GB left, or when what it knows takes about 96 MB of memory. The numbers are in
  `src/shelf.rs` and `src/showcase.rs`.
* **What it keeps** lies in `keep/showcase`: five text files (`paints`, `votes`, `loads`, `notes`, `reports`) and the folder
  `pics` with three files for each paint job. No address of anybody is in there. The beginning of `src/shelf.rs` says what
  the lines mean.
* **To put something right by hand:** stop the server, edit, start it. A line that is not understood is passed over and
  counted in the log. A name in there is the player's name in small or large letters; whoever is called differently after
  `names.sh move` needs his lines changed here, too (`sed -i 's/ OLD / NEW /'` on the five files).
* **A copy:** `sudo tar -C keep -czf showcase.tgz showcase`, also while it runs.
* **The text files do not grow for ever:** one that is mostly about what is over is written anew, at the start and while
  the server runs (log: `votes is written anew, 12 lines instead of 5000`). How it was stays beside it as `votes.1`, until
  the next time. A file with a line that is not understood is left as it is.
* **If the server dies while it reads the folder** (no memory), it tries once more at the next start, and after that the
  Showcase stays closed and the matches run. The log says so; look at the files, delete `keep/showcase/opening`.
* `keep/showcase/review` is what the window reads; it is written anew by itself.

## A new version of the server

Step 2 again, then on the box (the folder `keep` came with 0.4.0; made by Docker itself it would be root's, and the server
could not write into it):

    cd /opt/calypso-server/deploy
    mkdir -p keep && sudo chown 65534:65534 keep && sudo chmod 700 keep
    docker compose up -d --build

The gap is about a second, and the players come back by themselves. The version file is not touched. The first line of
the log says which server it is (`calypso-server 0.6.0 is listening on port 36100, for version 1.1.13 of the game`).

An older server does not know all the options in `command` of compose.yml and stops at once: going back means its program
**and** its compose.yml. So keep both before an update (`cp compose.yml compose.yml.v040`, `docker tag calypso-server:local
calypso-server:v040`), and `keep` as well (`sudo cp -a keep keep.before-050`). A server before 0.5.0 leaves the register
alone.

## Look at it

    cd /opt/calypso-server/deploy
    docker compose logs -f --tail 100      who comes and goes, a summary every 10 minutes (Ctrl+C ends it)
    docker compose logs -t --since 24h     the same with dates
    docker compose ps                      is it running, is it healthy
    docker stats --no-stream calypso-server
    docker compose restart
    docker compose stop                    until "docker compose start", also after a restart of the box

The times are UTC. Lines have the players' names and their addresses in the game's own network (10.77.x.y). Of a public
address only the front is written down (203.0.113.*), and only when too many connections come from there. At most 20 MB are
kept, the oldest go first; somebody who comes and goes all the time cannot wash the last days out of it: after 4000 lines
at once it is one a second, and `(... lines left out)` says how many more there were.

| line | what it means |
|---|---|
| `there is no version in /etc/calypso/version` | step 3 is missing, or not everybody may read the file (`chmod -R a+rX etc`); it starts over and over until it can |
| `port 36100: Address in use` | something else has the port: `sudo ss -tulpn \| grep 36100` |
| `refused NAME: another version` | he needs the update |
| `refused NAME: the name is taken` | somebody from another place has it; the game tries again with a number behind it |
| `NAME is banned and kept out` | he tried, or was on when his name came on the list; said once for every address |
| `NAME is kept out: on the PC of X, who is banned` | X with a new name |
| `NAME is kept out: from the house of X, who is banned` | X with a new name, or somebody who lives there |
| `refused NAME: his name is playing on another PC` | a PC with a copied Windows and Calypso folder, or the old connection is not over yet; the game tries again every 10 s |
| `-new- came` | somebody who has no name yet: his game is open, but he is in no online game |
| `NAME is a new name (113 names)` | he has just taken it |
| `the board of NAME has the number of another PC, too` | both are on at once; the one who came later is asked for a name |
| `names: ...` | what came of an order of names.sh |
| `honors: ...` | what came of an order of honors.sh, or what had to go with a name |
| `THE HONORS CANNOT BE WRITTEN` | the disk is full, or `keep` is not 65534's; they count all the same, and it tries again every 10 s |
| `NAMES ARE OFF, THE REGISTER CANNOT BE USED: ...` | see "Names"; nobody loses his name by it, but look at it now |
| `THE REGISTER OF NAMES CANNOT BE WRITTEN, SO NOBODY GETS A NEW ONE: ...` | is the disk full, or does `keep` not belong to 65534? |
| `NAME is not let in: changed exe 3f9a12c4` | his files are changed; the first digits of the sum he has |
| `GAME FILES OF 1.1.8: TOO MANY PLAYERS WOULD BE SHUT OUT BY ...` | most likely our own list is wrong; that kind is only counted until `etc/files` is changed |
| `refused NAME: no room` | more than 32 players behind one address, or 2000 in all |
| `too many connections from 203.0.113.*` | an attack or a broken program; it is kept out, the others notice nothing |
| `cannot take a connection` | out of sockets: raise `nofile` in compose.yml |
| `the showcase is open` / `closed` | see "Showcase" |
| `THE SHOWCASE STAYS CLOSED, ITS FOLDER CANNOT BE USED` | the line says why (mostly: `keep` does not belong to 65534, or `paints` is gone while the pictures are there, or there is more in it than the memory allows, or the server died over it twice: see "Showcase"). The matches run. Nothing in there is touched; it tries again every minute |
| `THE SHOWCASE CANNOT WRITE ... ANEW` | the old text file stays and goes on being used; it tries again after ten minutes |
| `THE SHOWCASE CANNOT WRITE` / `CANNOT KEEP A PAINT JOB` | is the disk full? Whoever wanted something was told that it did not work |
| `showcase: N lines of ... are not understood` | somebody has edited it, or the disk has a fault: the first such line is named |
| `a mistake in the Showcase` | as the next one; the matches do not notice |
| `a mistake in the server` | the lines before it say where; it goes on by itself. Please keep those lines |

If the box has several addresses, add `"--bind", "ADDRESS"` for each one players use to `command` in compose.yml: over
UDP the answers must come from the address the question went to.

## If somebody attacks it

It is built for that and there is nothing to do. Tried with 2000 players on one processor core and, at the same time,
380,000 rubbish datagrams and 3,700 new connections a second: everybody stayed on, every list of games was complete, and
everybody was brought together with whom he wanted.

What is more than the box's line can carry has to be kept out before it gets there; OVH does that by itself.

## Remove it

    cd /opt/calypso-server/deploy && docker compose down --rmi all
    sudo ufw delete allow 36100/tcp
    sudo ufw delete allow 36100/udp
    sudo rm -r /opt/calypso-server
    docker image rm rust:1-alpine
    docker builder prune

The last two are only for a server that was built on the box, and also help while it stays: they free what only the build
needed (the next one takes a few minutes again). `builder prune` clears the build cache of everything on the box, no
container and no data.

## Without Docker

The file from step 2 ("Built here", on Linux the same commands without `--config deploy/wsl.toml`) runs by itself on any
Linux for x86-64, also under systemd (`DynamicUser=yes`, `LimitNOFILE=8192`, `Restart=always`).
