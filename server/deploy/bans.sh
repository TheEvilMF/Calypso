#!/bin/sh
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Who is on, who is banned; ban somebody, let him in again. For the window "Calypso Bans" (tools/ban_app) and by hand:
#   sh bans.sh show
#   sh bans.sh ban NAME [forever | SECONDS [REASON in base64]]
#   sh bans.sh unban NAME
#   sh bans.sh forget NAME          what the match reports say about him so far does not count (a ban does that, too)
#   sh bans.sh reports on | off     do the games send what they saw in a match? (README.md, "Match reports")
export LC_ALL=C
cd "$(dirname "$0")" || exit 1
L=etc/banned; now=$(date +%s)
[ -e $L ] || { echo '# who is kept out: NAME, until when (seconds since 1970, or forever), why' > $L; chmod 644 $L; }
if [ "$1" = reports ]; then
    case "$2" in on|off) echo "$2" > etc/reports.new && chmod 644 etc/reports.new && mv etc/reports.new etc/reports || exit 1;; *) echo "on or off"; exit 2;; esac
elif [ "$1" != show ]; then
    case "$2" in ''|[!A-Za-z]*|*[!A-Za-z0-9_-]*) echo "not a name"; exit 2;; esac
    # one at a time, and the server never sees half a file
    exec 9> .bans.lock && flock 9 || exit 1
    # all lines but his; those that are over go, too
    [ "$1" = forget ] || {
    tr -d '\000' < $L | grep -aviE "^[[:space:]]*$2([^A-Za-z0-9_-].*)?$" | awk -v now="$now" '!($2 ~ /^[0-9]+$/ && $1 !~ /^#/ && $2 + 0 <= now)' > .banned.new || exit 1
    case "$1" in
        ban)
            case "$3" in ''|forever) until=forever;; *[!0-9]*) echo "not a time"; exit 2;; *) until=$((now + $3));; esac
            case "$4" in *[!A-Za-z0-9+/=]*) echo "not a reason"; exit 2;; esac
            why=$(printf %s "$4" | base64 -d 2>/dev/null | tr -d '\000-\037\177' | head -c 300)
            printf '%s %s %s\n' "$2" "$until" "$why" >> .banned.new || exit 1;;
        unban) ;;
        *) echo "show, ban, unban, forget or reports"; exit 2;;
    esac
    [ -s .banned.new ] || echo '# who is kept out: NAME, until when (seconds since 1970, or forever), why' > .banned.new || exit 1
    chmod 644 .banned.new && mv .banned.new $L || exit 1
    }
    # what is known of him from now back; nobody needs a line that is older than the reports themselves
    case "$1" in forget|ban) { [ ! -e etc/forget ] || tr -d '\000\r' < etc/forget | awk -v n="$2" -v old="$((now - 3456000))" 'NF == 2 && tolower($1) != tolower(n) && $2 + 0 > old'; echo "$2 $now"; } > .forget.new && chmod 644 .forget.new && mv .forget.new etc/forget || exit 1;; esac
fi
tr -d '\r' < $L | awk -v now="$now" '/^[[:space:]]*(#|$)/ { next } { n = $1; $1 = ""; sub(/^ +/, "") }
    $0 == "" || /^#/ { print "banned", n, "forever"; next }
    $1 ~ /^[0-9]+$/ { if ($1 + 0 > now) print "banned", n, $0; next }
    $1 == "forever" { print "banned", n, $0; next }
    { print "banned", n, "forever", $0 }'
# the folder is the server's own, and may be closed for everybody else
see() { if [ -x keep ]; then cat "$1"; else sudo -n cat "$1"; fi 2>/dev/null; }
see keep/status | grep -aE '^(here|try) [A-Za-z0-9_ -]+$'
see keep/suspects | grep -aE '^(reports|held|suspect|case) [A-Za-z0-9_.,+~ -]+$'
see keep/showcase/review | grep -aE '^showcase (on|off) [0-9 ]+$'
echo "end $now $(docker inspect -f '{{.State.Status}}' calypso-server 2>/dev/null)"
