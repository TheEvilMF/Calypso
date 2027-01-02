#!/bin/sh
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Ghost auras, and names in colors (README.md, "Auras and names in colors"). They belong to a name of the register. Calypso Bans does the same with its page AURA AND NAMES.
#   sh honors.sh show                       who has what, who has his on now, who is here, who has a name
#   sh honors.sh aura NAME on|off
#   sh honors.sh name NAME EFFECT [SPEED [COLOR [COLOR [COLOR]]]]     or: name NAME off
#        plain two-colors rainbow fire ice gold toxic electric ghost blood pulse chrome;  SPEED 1 to 5 (3);  COLOR six digits like FF8A10 (left out: the usual ones)
#   sh honors.sh save                       the file, for a copy off the box: sh honors.sh save > file
export LC_ALL=C
cd "$(dirname "$0")" || exit 1
bad() { echo "$1"; exit 2; }
name() { case "$1" in ''|[!A-Za-z]*|*[!A-Za-z0-9_-]*|?|??|????????????????*) bad "not a name: $1";; esac; }
# the folder is the server's own
see() { cat "keep/$1" 2>/dev/null || sudo -n cat "keep/$1" 2>/dev/null; }
show() {
    on=$(awk 'NF && $1 !~ /^#/ { print $1; exit }' etc/names 2>/dev/null | tr -d '\r'); [ "$on" = on ] || on=off
    h=$(see honors | tr -d '\r'); [ -n "$h" ] || on=none
    { echo "$h"; echo "= status"; see status; echo "= names"; see names; } | tr -d '\r' | awk -v on="$on" -v now="$(date +%s)" '
        BEGIN { split("plain two-colors rainbow fire ice gold toxic electric ghost blood pulse chrome", word, " "); word[0] = "off"; print "honors " on }
        $1 == "=" { part = $2; next }
        part == "" && $1 == "honor" && NF == 9 { print "honor", $2, $3, (($4 in word) ? word[$4] : "plain"), $5, $6, $7, $8, $9; aura[$2] = $3; n++ }
        part == "status" && $1 == "wears" && aura[$2] { print "wears", $2 }
        part == "status" && $1 == "here" && $2 ~ /^[A-Za-z]/ { here[$2] = 1; print "here", $2 }
        part == "names" && $1 == "name" && !($2 in here) { print "known", $2 }
        END { print "end", now, n + 0 }'
}
order() {
    exec 9> .honors.lock && flock 9 || exit 1
    # the numbers only go up, whatever the clock does
    n=$(date +%s%N); last=$(tail -n 1 etc/honors_orders 2>/dev/null | cut -d ' ' -f 1); was=$(see honors | awk '$1 == "order" { print $2 }')
    for o in "$last" "$was"; do case "$o" in ''|*[!0-9]*) ;; *) [ "$n" -gt "$o" ] || n=$((o + 1));; esac; done
    # the last 200 are enough, should the server's own file be lost; the server never sees half of this one
    { tail -n 200 etc/honors_orders 2>/dev/null; echo "$n $*"; } > etc/honors_orders.new && chmod 644 etc/honors_orders.new && mv etc/honors_orders.new etc/honors_orders || exit 1
    exec 9>&-
    i=0; while [ $i -lt 25 ]; do
        sleep .2; i=$((i + 1))
        s=$(see honors | tr -d '\r' | awk -v n="$n" '$1 == "said" && $2 "" == n "" { sub(/^said [0-9]+ /, ""); print; exit }')
        case "$s" in ok) show; return;; "no "*) echo "${s#no }"; exit 3;; esac
    done
    echo "The server does not answer. Is it 0.6.0?"; exit 3
}
case "$1" in
    show) show;;
    aura) name "$2"; case "$3" in on|off) ;; *) bad "on or off?";; esac; [ $# -eq 3 ] || bad "on or off, and nothing behind it"; order aura "$2" "$3";;
    name) name "$2"; [ $# -le 7 ] || bad "at most three colors"
        case "$3" in off) [ $# -eq 3 ] || bad "off, and nothing behind it";; plain|two-colors|rainbow|fire|ice|gold|toxic|electric|ghost|blood|pulse|chrome) ;; *) bad "no such effect: $3";; esac
        [ $# -lt 4 ] || case "$4" in [1-5]) ;; *) bad "the speed is a number from 1 to 5";; esac
        who=$2; what=$3; speed=$4; shift 3; [ $# -eq 0 ] || shift
        for c in "$@"; do case "$c" in [0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]) ;; *) bad "a color is six digits, like FF8A10: $c";; esac; done
        order name "$who" "$what" ${speed:+"$speed"} "$@";;
    save) see honors || { echo "nobody has any yet, or it needs: sudo sh honors.sh save"; exit 1; };;
    *) sed -n '2,/^export/{/^#/s/^# \{0,1\}//p}' "$(basename "$0")"; exit 2;;
esac
