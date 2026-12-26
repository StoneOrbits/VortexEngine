#!/bin/bash
#
# Build once, then upload to every chip at the same time with a progress bar for
# each one. A chip that fails is tried again until it works, ctrl+c gives up.
#
#   ./upload.sh                 upload to /dev/ttyACM1 - /dev/ttyACM8
#   ./upload.sh 1 3 /dev/ttyX   upload to only these ports

cd "$(dirname "${BASH_SOURCE[0]}")" || exit 1

PORTS=()
for arg in "${@:-1 2 3 4 5 6 7 8}"; do
    for p in $arg; do
        [[ $p =~ ^[0-9]+$ ]] && p="/dev/ttyACM$p"
        PORTS+=("$p")
    done
done
COUNT=${#PORTS[@]}

TTY=0; [ -t 1 ] && TTY=1
LOGS=$(mktemp -d "${TMPDIR:-/tmp}/vortex-upload.XXXXXX") || exit 1

RESET=$'\e[0m' BOLD=$'\e[1m' DIM=$'\e[2m'
RED=$'\e[38;2;255;85;100m' GREEN=$'\e[38;2;80;230;140m'
YELLOW=$'\e[38;2;255;200;80m' CYAN=$'\e[38;2;90;200;255m'
if ((!TTY)); then RESET= BOLD= DIM= RED= GREEN= YELLOW= CYAN=; fi
SPINNER=(⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏)

# ---------------------------------------------------------------- cleanup

WORKERS=
kill_tree() {
    local child
    for child in $(pgrep -P "$1"); do kill_tree "$child"; done
    kill "$1" 2>/dev/null
}
finish() { ((TTY)) && printf '\e[?25h'; }
interrupted() {
    [ -n "$WORKERS" ] && kill_tree "$WORKERS"
    printf '\n%sInterrupted%s, a chip that was still writing needs to be uploaded again\n' "$YELLOW" "$RESET"
    printf '  %sLogs: %s%s\n' "$DIM" "$LOGS" "$RESET"
    exit 130
}
trap finish EXIT
trap interrupted INT TERM
((TTY)) && printf '\e[?25l'

# ------------------------------------------------------------------ build

make > "$LOGS/build.log" 2>&1 &
WORKERS=$!
SECONDS=0 tick=0
((TTY)) || echo "Building..."
while kill -0 "$WORKERS" 2>/dev/null; do
    ((TTY)) && printf '\r  %s%s%s Building %s%ds%s\e[K' "$CYAN" \
        "${SPINNER[tick++ % 10]}" "$RESET" "$DIM" "$SECONDS" "$RESET"
    sleep 0.1
done
((TTY)) && printf '\r\e[K'
if ! wait "$WORKERS"; then
    tail -n 30 "$LOGS/build.log"
    printf '  %s✗ Build failed%s, full log: %s\n' "$RED" "$RESET" "$LOGS/build.log"
    exit 1
fi
WORKERS=
printf '  %s✓%s Built %sin %ds%s\n\n' "$GREEN" "$RESET" "$DIM" "$SECONDS" "$RESET"

# ---------------------------------------------------------------- workers

# reads the output of one upload and reports lines of: index|kind|value
parse() {
    local i=$1 line total=0 size=0 written=0 pct last=-1 failed=0
    while IFS= read -r line; do
        if [[ $line =~ ^Connecting ]]; then
            echo "$i|state|connecting"
        elif [[ $line =~ ^MAC:\ *([0-9a-fA-F:]+) ]]; then
            echo "$i|mac|${BASH_REMATCH[1]}"
        elif [[ $line =~ erased\ from\ (0x[0-9a-f]+)\ to\ (0x[0-9a-f]+) ]]; then
            # printed for every file before any are written, adds up the total
            ((total += BASH_REMATCH[2] - BASH_REMATCH[1] + 1))
            echo "$i|state|erasing"
        elif [[ $line =~ ^Compressed\ ([0-9]+)\ bytes ]]; then
            size=${BASH_REMATCH[1]}
        elif [[ $line =~ ^Writing\ at.*\(([0-9]+)\ %\) ]]; then
            ((pct = total ? (written + size * BASH_REMATCH[1] / 100) * 100 / total : 0))
            ((pct > 99)) && pct=99
            ((pct != last)) && echo "$i|pct|$pct"
            last=$pct
        elif [[ $line =~ ^Wrote\ [0-9]+\ bytes ]]; then
            ((written += size))
        elif ((!failed)) && [[ $line =~ ^A\ (fatal|serial\ exception)\ error\ occurred:\ (.*) ]]; then
            failed=1
            echo "$i|error|${BASH_REMATCH[2]//|/ }"
        fi
    done
}

upload() {
    local i=$1 port=$2 log="$LOGS/${2##*/}.log" try=1
    if [ ! -e "$port" ]; then
        echo "$i|skip|"
        return
    fi
    while true; do
        echo "$i|try|$try"
        # esptool's stub loader sometimes hangs on these chips, the loader built
        # into the chip works without it
        PYTHONUNBUFFERED=1 PORT="$port" UPLOAD_FLAGS=--no-stub make upload 2>&1 |
            tee -a "$log" | parse "$i"
        ((PIPESTATUS[0] == 0)) && break
        echo "$i|retry|"
        ((try++))
        sleep 1
        # a chip can drop off usb for a moment, wait for it to come back
        while [ ! -e "$port" ]; do sleep 0.5; done
    done
    echo "$i|done|"
}

# ---------------------------------------------------------------- display

STATE=() PCT=() MAC=() ERROR=() TOOK=() NOTE=()
for ((i = 0; i < COUNT; i++)); do
    STATE[i]=starting PCT[i]=0 MAC[i]= ERROR[i]= TOOK[i]= NOTE[i]=
done

# bar <percent> <width> <state>, sets BAR
bar() {
    local pct=$1 width=$2 state=$3 full c t r g b
    full=$((pct * width / 100))
    BAR=
    for ((c = 0; c < width; c++)); do
        if ((c >= full)); then
            BAR+=$'\e[38;2;60;60;75m━'
        elif [ "$state" = retry ]; then
            BAR+="${RED}━"
        elif [ "$state" = done ]; then
            BAR+="${GREEN}━"
        else
            # fade from violet through pink to orange
            t=$((c * 200 / width))
            if ((t < 100)); then
                r=$((130 + 125 * t / 100)) g=$((90 - 10 * t / 100)) b=$((255 - 75 * t / 100))
            else
                r=255 g=$((80 + 100 * (t - 100) / 100)) b=$((180 - 110 * (t - 100) / 100))
            fi
            BAR+=$'\e[38;2;'"$r;$g;${b}m━"
        fi
    done
    BAR+=$RESET
}

DRAWN=0
draw() {
    ((TTY)) || return
    local cols width i icon color text out= sum=0 active=0 ok=0 room
    cols=$(tput cols 2>/dev/null) || cols=80
    # everything but the bar and the status text takes 32 columns
    width=$((cols - 32 - 24))
    ((width > 40)) && width=40
    ((width < 5)) && width=5
    room=$((cols - 32 - width))
    ((room < 1)) && room=1
    for ((i = 0; i < COUNT; i++)); do
        icon=${SPINNER[tick % 10]} color=$CYAN text=${STATE[i]}
        case ${STATE[i]} in
        done) icon=✓ color=$GREEN text="done in ${TOOK[i]}s${NOTE[i]}" ;;
        retry) icon=↻ color=$RED text=${ERROR[i]:-trying again} ;;
        skip) icon=· color=$DIM text="not connected" ;;
        *) text+=${NOTE[i]} ;;
        esac
        if [ "${STATE[i]}" != skip ]; then
            ((active++, sum += PCT[i]))
            [ "${STATE[i]}" = done ] && ((ok++))
        fi
        bar "${PCT[i]}" "$width" "${STATE[i]}"
        # the end of the MAC is enough to tell the chips apart
        printf -v line '  %s%s%s %-9.9s %s%-8.8s%s %s %3d%%  %s%s%s\e[K\n' "$color" "$icon" "$RESET" \
            "${PORTS[i]##*/}" "$DIM" "${MAC[i]: -8}" "$RESET" "$BAR" "${PCT[i]}" \
            "$color" "${text:0:room}" "$RESET"
        out+=$line
    done
    ((active)) && sum=$((sum / active))
    bar "$sum" "$width" "$( ((active && ok == active)) && echo done)"
    printf -v line '\e[K\n  %s  %-9s %-8s %s %3d%%%s  %s\e[K\n' "$BOLD" "All" "$ok/$active" \
        "$BAR$BOLD" "$sum" "$RESET" "${DIM}${SECONDS}s${RESET}"
    out+=$line
    ((DRAWN)) && printf '\e[%dA' $((COUNT + 2))
    printf '%s' "$out"
    DRAWN=1
}

# ----------------------------------------------------------------- upload

SECONDS=0
exec {EVENTS}< <(
    # the main script handles ctrl+c
    trap '' INT
    for ((i = 0; i < COUNT; i++)); do upload "$i" "${PORTS[i]}" & done
    wait
)
WORKERS=$!

next=0
while true; do
    IFS='|' read -r -t 0.1 -u "$EVENTS" i kind value
    status=$?
    if ((status == 0)); then
        case $kind in
        try)
            STATE[i]=starting PCT[i]=0
            ((value > 1)) && NOTE[i]=" (try $value)"
            ;;
        retry) STATE[i]=retry ;;
        state) STATE[i]=$value ;;
        mac) MAC[i]=$value ;;
        pct) STATE[i]=writing PCT[i]=$value ;;
        error) ERROR[i]=$value ;;
        done) STATE[i]=done PCT[i]=100 TOOK[i]=$SECONDS ;;
        skip) STATE[i]=skip ;;
        esac
        if ((!TTY)); then
            case $kind in
            done) echo "${PORTS[i]}: done in ${TOOK[i]}s${NOTE[i]}" ;;
            retry) echo "${PORTS[i]}: trying again, ${ERROR[i]:-upload failed}" ;;
            skip) echo "${PORTS[i]}: not connected" ;;
            esac
        fi
    elif ((status <= 128)); then
        # every upload has finished
        break
    fi
    # redraw at most 10 times a second
    now=${EPOCHREALTIME//[!0-9]/}
    if ((now >= next)); then
        ((next = now + 100000, tick++))
        draw
    fi
done
WORKERS=
draw

# ---------------------------------------------------------------- summary

ok=0
for ((i = 0; i < COUNT; i++)); do
    [ "${STATE[i]}" = done ] && ((ok++))
done
echo
rm -rf "$LOGS"
if ((!ok)); then
    printf '  %sNo chips connected%s\n' "$YELLOW" "$RESET"
    exit 1
fi
printf '  %s✓ Uploaded to %d chip%s%s\n' "$GREEN$BOLD" "$ok" "$( ((ok != 1)) && echo s)" "$RESET"
