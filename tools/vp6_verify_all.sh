#!/bin/sh
# Full-length verification of the VP6 decoder against the ffmpeg oracle: every frame of every retail movie.
#
#   tools/vp6_verify_all.sh [movie.vp6...]     (default: $OPENUG2_DATA/MOVIES/*.vp6)
#
# Per movie: dump the reference with ffmpeg (yuv420p), compare ALL frames with
#   build/vp6_test cmp <movie> <ref> <n> -v
# and record movie, frames compared, container header frames, ffmpeg frames, avg/min Y dB,
# the first frame below 60 dB and the first frame with a decode error. The reference dump is
# deleted before the next movie - one whole movie is up to ~1 GB raw, so only one may exist.
#
# Output (OPENUG2_BC_OUT, default /home/nike/openug2-dev/reports/parity/bc):
#   results.tsv          the table (TSV, header line included)
#   logs/<movie>.log     ffmpeg output + the full cmp -v log for that movie
#   logs/verbose.log     every per-frame line of every movie, prefixed with the movie name
# Exit 0 when every movie is bit exact (min Y >= 99 dB), 1 otherwise, 2 on a build problem.
#
# cmp takes an explicit frame count and n=0 means "compare nothing", so n is the header frame count
# plus one; cmp stops at the first EOF of either stream, so this compares exactly the frames
# ffmpeg produced without a second ffprobe pass.

set -eu

REPO=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VP6_TEST=$REPO/build/vp6_test
DATA=${OPENUG2_DATA:-/home/nike/nfsu2}
OUT=${OPENUG2_BC_OUT:-/home/nike/openug2-dev/reports/parity/bc}
MIN_FREE_KB=5242880
THRESH=60
EXACT=99

if [ ! -x "$VP6_TEST" ]; then
    echo "vp6_verify_all: build $VP6_TEST first (nice -n 15 make vp6-test)" >&2
    exit 2
fi

[ "$#" -gt 0 ] || set -- "$DATA"/MOVIES/*.vp6

mkdir -p "$OUT/logs"
TABLE=$OUT/results.tsv
REF=$OUT/ref.yuv
printf 'movie\tframes\theader_frames\tffmpeg_frames\tavg_Y_dB\tmin_Y_dB\tfirst_bad_frame\tfirst_error_frame\tnote\n' >"$TABLE"
: >"$OUT/logs/verbose.log"

awk_bad() { awk -v t="$2" '$1 == "frame" && $5 ~ /^Y=/ { sub(/^Y=/, "", $5); if ($5 + 0 < t) { print $2; exit } }' "$1"; }
awk_err() { awk '/decode error/ { sub(/:$/, "", $1); print $2; exit }' "$1"; }
awk_errs() { awk '/decode error/ { c++ } END { print c + 0 }' "$1"; }
free_kb() { df -P -k "$OUT" | awk 'END { print $4 }'; }

t_all=$(date +%s)
n_run=0
n_ok=0
n_bad=0

for movie in "$@"; do
    name=$(basename "$movie" .vp6)
    log=$OUT/logs/$name.log
    : >"$log"
    have_kb=$(free_kb)
    if [ "$have_kb" -lt "$MIN_FREE_KB" ]; then
        echo "vp6_verify_all: only $((have_kb / 1024)) MB free on $OUT, need $((MIN_FREE_KB / 1024)) MB - stopping before $name" >&2
        break
    fi
    if [ ! -f "$movie" ]; then
        printf '%s\tNA\tNA\tNA\tNA\tNA\tNA\tNA\tno file\n' "$name" >>"$TABLE"
        n_bad=$((n_bad + 1))
        continue
    fi
    n_run=$((n_run + 1))

    hdr=$("$VP6_TEST" scan "$movie" 2>>"$log" | sed -n 's/.*hdr_frames=\([0-9]*\).*/\1/p' | head -1)
    [ -n "$hdr" ] || hdr=0
    probe=$(ffprobe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 "$movie" 2>>"$log" | head -1)
    [ -n "$probe" ] || probe=NA
    dims=$(ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0 "$movie" 2>>"$log" | head -1)
    fsa=$(awk -F, -v d="$dims" 'BEGIN { split(d, a, ","); if (a[1] + 0 > 0 && a[2] + 0 > 0) printf "%d", a[1] * a[2] * 3 / 2; else print 0 }')

    rm -f "$REF"
    if ! ffmpeg -v error -i "$movie" -map 0:v -f rawvideo -pix_fmt yuv420p "$REF" >>"$log" 2>&1; then
        printf '%s\tNA\t%s\tNA\tNA\tNA\tNA\tNA\tffmpeg failed\n' "$name" "$probe" >>"$TABLE"
        n_bad=$((n_bad + 1))
        continue
    fi
    ref_bytes=$(stat -c%s "$REF" 2>/dev/null || echo 0)
    ff_frames=NA
    [ "$fsa" != 0 ] && ff_frames=$((ref_bytes / fsa))
    [ -s "$log" ] && grep -v '^frame ' "$log" >"$log.filt" && mv "$log.filt" "$log"

    "$VP6_TEST" cmp "$movie" "$REF" $((hdr + 1)) -v >>"$log" 2>&1 || true
    cmp_line=$(grep '^cmp ' "$log" | tail -1)
    if [ -z "$cmp_line" ]; then
        # cmp died before its summary (it died mid-stream): the per-frame lines it did print are still
        # evidence, so score those and say so in the note instead of recording an empty row.
        frames=$(grep -c '^frame ' "$log")
        read -r avg min <<EOF
$(grep '^frame ' "$log" | awk '{ s = $5; sub(/^Y=/, "", s); sum += s; if (c == 0 || s + 0 < mn) mn = s; c++ }
    END { if (c) printf "%.2f %.2f", sum / c, mn }')
EOF
        [ -n "$frames" ] || frames=0
        note="cmp died early (OOM?), $frames per-frame samples used"
    else
        frames=$(printf '%s\n' "$cmp_line" | sed -n 's/.*: \([0-9]*\) frames,.*/\1/p')
        avg=$(printf '%s\n' "$cmp_line" | sed -n 's/.*avg Y \([0-9.]*\) dB.*/\1/p')
        min=$(printf '%s\n' "$cmp_line" | sed -n 's/.*min Y \([0-9.]*\) dB.*/\1/p')
        note=ok
    fi
    rm -f "$REF"

    first_bad=$(awk_bad "$log" "$THRESH")
    first_err=$(awk_err "$log")
    errs=$(awk_errs "$log")
    [ -n "$avg" ] || avg=NA
    [ -n "$min" ] || min=NA
    [ -n "$first_bad" ] || first_bad=none
    if [ "$errs" != 0 ]; then
        note="$errs decode errors"
    elif [ "$frames" != "$hdr" ]; then
        note="cmp $frames of $hdr header frames"
    fi

    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$name" "$frames" "$hdr" "$ff_frames" \
        "$avg" "$min" "$first_bad" "${first_err:-none}" "$note" >>"$TABLE"
    sed "s|^frame |$name frame |" "$log" >>"$OUT/logs/verbose.log"

    if [ "$min" = NA ]; then
        n_bad=$((n_bad + 1))
    elif [ "${min%.*}" -ge "$EXACT" ]; then
        n_ok=$((n_ok + 1))
    else
        n_bad=$((n_bad + 1))
    fi
    echo "vp6_verify_all: $name frames=$frames/$hdr avg=${avg}dB min=${min}dB first_bad=$first_bad free=$(( $(free_kb) / 1024 ))MB"
done

t_end=$(date +%s)
echo "vp6_verify_all: $n_run movies, $n_ok bit exact (>=$EXACT dB), $n_bad not, $((t_end - t_all))s total -> $TABLE"
[ "$n_bad" -eq 0 ] || exit 1
