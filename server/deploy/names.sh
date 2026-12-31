#!/bin/sh
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Names for ever (README.md, "Names"): switch them on and off, look into the register, and put something right by hand. The last is for emergencies.
#   sh names.sh on [N] | off        everybody needs a name of his own, at most N new ones at once from one house (4), then one more every 6 hours
#   sh names.sh show [PART]         NAME, since when, how many numbers of his PC are known: board, Windows, Linux, key
#   sh names.sh move NAME FROM      he has a new PC: the PC that is called FROM now is NAME from now on, and FROM is free again
#   sh names.sh free NAME           the name is free, and its PC is asked for a name anew
#   sh names.sh board NAME          the number of his board is in many PCs, so somebody else is called like him: it does not count any more
#   sh names.sh more WHO N          N more new names for one house now. WHO: its address, or a name that is on from there
#   sh names.sh save                the register and its salt, for a copy off the box: sh names.sh save > file
export LC_ALL=C
cd "$(dirname "$0")" || exit 1
name() { case "$1" in ''|[!A-Za-z]*|*[!A-Za-z0-9_-]*) echo "not a name: $1"; exit 2;; esac; }
number() { case "$1" in ''|0*|*[!0-9]*|?????*) echo "not a number from 1 to 1000: $1"; exit 2;; esac; [ "$1" -le 1000 ] || { echo "at most 1000"; exit 2; }; }
# the folder is the server's own
see() { cat "keep/$1" 2>/dev/null || sudo -n cat "keep/$1"; }
# the server never sees half a file
put() { chmod 644 "$1.new" && mv "$1.new" "$1"; }
said() { docker logs --since "$since" calypso-server 2>&1 | grep -a ' names: '; }
order() {
    exec 9> .names.lock && flock 9 || exit 1
    since=$(date +%s); before=$(said | wc -l)
    { cat etc/names_orders 2>/dev/null; echo "$(date +%s%N) $*"; } > etc/names_orders.new && put etc/names_orders || exit 1
    echo "asked for: $*. What the server says:"
    for i in 1 2 3 4 5; do sleep 1; said | tail -n +$((before + 1)) | grep . && return; done
    echo "nothing yet. Are names on? docker compose logs --tail 20"
}
case "$1" in
    on) [ -z "$2" ] || number "$2"; echo "on${2:+ $2}" > etc/names.new && put etc/names && cat etc/names;;
    off) echo off > etc/names.new && put etc/names && cat etc/names;;
    show) see names 2>/dev/null | tr -d '\r' | awk -v part="$2" 'BEGIN { part = tolower(part) } $1 == "end" { whole = $2 }
        $1 == "name" { all++; if (part != "" && !index(tolower($2), part)) next
            b = g = l = k = 0; off = ""
            for (i = 4; i <= NF; i++) { c = substr($i, 1, 1); if (c == "B") off = "  (its board does not count)"; c = tolower(c); b += c == "b"; g += c == "g"; l += c == "l"; k += c == "k" }
            printf "%-16s %s  board %d, Windows %d, Linux %d, key %d%s\n", $2, strftime("%Y-%m-%d %H:%M", $3), b, g, l, k, off }
        END { if (!NR) { print "there is no register yet, or it needs: sudo sh names.sh show"; exit 1 }
            if (whole == "" || whole != all) { print "THE REGISTER IS NOT WHOLE"; exit 1 } print all " names" }';;
    move) name "$2"; name "$3"; order move "$2" "$3";;
    free|board) name "$2"; order "$1" "$2";;
    more) case "$2" in ''|*[!A-Za-z0-9_.:-]*) echo "whose house?"; exit 2;; esac; number "$3"; order more "$2" "$3";;
    save) echo "---- names ----"; see names || exit 1; echo "---- names.salt ----"; see names.salt || exit 1; echo "---- end ----";;
    *) sed -n '2,/^export/{/^#/s/^# \{0,1\}//p}' "$(basename "$0")"; exit 2;;
esac
