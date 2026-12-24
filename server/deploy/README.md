# calypso-server on the box

It shows the players to each other and brings them together; the matches themselves run directly between the players. So
it needs little: a few MB of memory, hardly any processor, one port (36100, TCP **and** UDP). It keeps nothing on disk.
If it stops, running matches go on, and the players come back to it by themselves within seconds after it starts again.

`BOX` below stands for the box as you type it for ssh (`user@address`). The box needs Docker with `docker compose`.

## Install

1. On the box, a folder for it:

       ssh BOX
       sudo mkdir -p /opt/calypso-server && sudo chown $USER /opt/calypso-server

2. The program, one of two ways (and the same way again for every update).

   **Built here.** What runs on the box is the very file that was built from the tested sources, 0.6 MB, and the box has
   nothing to compile. Rust needs `rustup target add x86_64-unknown-linux-musl` once. The first line runs all the tests
   as a Linux program in WSL and can be left out where there is no WSL (`cargo test --release` then tests on Windows):

       cd server
       cargo --config deploy/wsl.toml test --release --locked --target x86_64-unknown-linux-musl
       cargo build --release --locked --target x86_64-unknown-linux-musl
       scp -r .dockerignore deploy target/x86_64-unknown-linux-musl/release/calypso-server BOX:/opt/calypso-server/
       ssh BOX "echo CALYPSO_DOCKERFILE=deploy/Dockerfile.ready > /opt/calypso-server/deploy/.env"

   (To have it built on the box again some day, delete that `.env` there.)

   **Built on the box.** It takes a few minutes and about 2 GB of disk there (most of it can be deleted afterwards, see
   the end). It tests first, and if a test fails nothing is replaced:

       cd server
       scp -r Cargo.toml Cargo.lock .dockerignore src deploy BOX:/opt/calypso-server/

3. On the box, the version of the game that may play. It must be exactly the one the game says (`TM_VERSION` in
   `twistedmetal/src/tm_version.h`):

       cd /opt/calypso-server/deploy
       mkdir -p etc && echo "1.1.0" > etc/version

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

## A new version of the server

Step 2 again, then on the box:

    cd /opt/calypso-server/deploy && docker compose up -d --build

The gap is about a second, and the players come back by themselves. The version file is not touched. The first line of
the log says which server it is (`calypso-server 0.3.1 is listening on port 36100, for version 1.1.0 of the game`).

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
| `refused NAME: no room` | more than 32 players behind one address, or 2000 in all |
| `too many connections from 203.0.113.*` | an attack or a broken program; it is kept out, the others notice nothing |
| `cannot take a connection` | out of sockets: raise `nofile` in compose.yml |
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
