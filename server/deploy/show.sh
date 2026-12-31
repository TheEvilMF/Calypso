#!/bin/sh
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# The Showcase, the paint jobs of the players in the launcher (README.md, "Showcase"). For the window "Calypso Bans" (tools/ban_app) and by hand:
#   sh show.sh on | off             open it, close it. Nothing is lost while it is closed
#   sh show.sh show                 what was reported, and the newest: ID, reported how often, by whom, title or comment
#   sh show.sh remove ID [CID]      the paint job is gone and its file cannot be uploaded again; with CID only that comment
#   sh show.sh keep ID [CID]        it is all right: what was reported so far is settled
#   sh show.sh list | pic ID        the same for the window: the server's own list; a picture in base64
export LC_ALL=C
cd "$(dirname "$0")" || exit 1
R=keep/showcase/review; now=$(date +%s)
# the folder is the server's own
see() { cat "$1" 2>/dev/null || sudo -n cat "$1" 2>/dev/null; }
id() { case "$1" in ''|*[!0-9A-Za-z_-]*|?????????????????????????????????????????*) echo "not a number of the Showcase: $1"; exit 2;; esac; }
# the highest order the server has done; with 19 digits they are compared as words
done_() { see $R | awk '$1 == "showcase" { print $5; exit }'; }
order() {
    id "$2"; w=$1; [ "$#" -lt 3 ] || { id "$3"; w=${1}note; }
    [ -n "$(see $R | head -c 1)" ] || { echo "There is no Showcase on this server yet."; exit 1; }
    exec 9> .show.lock && flock 9 || exit 1
    was=$(done_); last=$(tail -n 1 etc/showcase_orders 2>/dev/null | cut -d ' ' -f 1); n=$(date +%s%N)
    for o in "$was" "$last"; do case "$o" in ''|*[!0-9]*) ;; *) [ "$n" -gt "$o" ] || n=$((o + 1));; esac; done
    # those that are done go; the server never sees half a file
    { [ ! -e etc/showcase_orders ] || awk -v d="${was:-0}" '$1 "" > d ""' etc/showcase_orders; echo "$n $w $2${3:+ $3}"; } > etc/showcase_orders.new && chmod 644 etc/showcase_orders.new && mv etc/showcase_orders.new etc/showcase_orders || exit 1
    exec 9>&-
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16; do
        sleep .5; d=$(done_); case "$d" in ''|*[!0-9]*) continue;; esac
        [ "$d" -lt "$n" ] || { echo "done $n"; echo "end $now"; return; }
    done
    echo "The online server has not answered yet. It will do it as soon as it runs."; exit 3
}
case "$1" in
    on|off) echo "$1" > etc/showcase.new && chmod 644 etc/showcase.new && mv etc/showcase.new etc/showcase && cat etc/showcase;;
    remove|keep) order "$@";;
    list) see $R | tr -d '\r' | grep -aE '^(showcase|paint|note) [0-9A-Za-z_./ -]+$|^end [0-9]+$';;
    pic) id "$2"; p=$(see $R | awk -v i="$2" '$1 == "paint" && $2 == i { print $13; exit }')
        case "$p" in ''|-|/*|*..*|*[!0-9A-Za-z_./-]*) echo "no picture"; exit 1;; esac
        see "keep/showcase/$p" | head -c 400000 | base64; echo "end $now";;
    show) see $R | tr -d '\r' | awk 'function text(h,   s, i, b) { if (h == "-") return ""; for (i = 1; i < length(h); i += 2) { b = (index(x, substr(h, i, 1)) - 1) * 16 + index(x, substr(h, i + 1, 1)) - 1; s = s (b < 32 || b == 127 ? "?" : sprintf("%c", b)) } return s }
        BEGIN { x = "0123456789abcdef" }
        $1 == "showcase" { print "The Showcase is " $2 ". " $3 " paint jobs, " $4 " reported things open."; ok = 1 }
        $1 == "note" { printf "%-22s reported %3d  %-16s comment: %s\n", $2 " " $3, $5, $6, text($7) }
        $1 == "paint" { printf "%-22s reported %3d  %-16s %s (%s)\n", $2, $9, $11, text($12), $3 }
        END { if (!ok) { print "There is no Showcase on this server yet."; exit 1 } }';;
    *) sed -n '2,/^export/{/^#/s/^# \{0,1\}//p}' "$(basename "$0")"; exit 2;;
esac
