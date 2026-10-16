#!/bin/bash
# play_record.sh - play the game in a window and capture the run as a vector.
#
# Hand-written repro vectors are guesswork, and this project's record shows how
# that goes: Crystalis's title screen sits on an attract timer and ignores input
# pressed outside a ~250-frame window, and three hand-written attempts to reach
# gameplay all missed it and were read as "the game ignores input". None of that
# is expressible as a schedule someone typed. This plays the game and records
# what the guest actually read, so the same run can be replayed headless and
# analysed frame by frame.
#
#   tools/play_record.sh <name> [frames]
#
# [frames] is IGNORED unless CRYS_UNLIMITED=0. The default is to run until you
# close the window, because how long it takes to reach the part you want is not
# knowable in advance and a capped run that stops short is worse than a long one.
# Pass CRYS_UNLIMITED=0 with [frames] when a fixed length is what you want.
#
# Everything lands in tmp/<name>/, one folder per run (AGENTS.md), and the
# folder is left holding:
#
#   repro.input   the recorded vector, replayable with `nes_game --input`
#   trace.log     CRYS_TRACE=1, including the game's scroll range
#   w_*.png       a screenshot every CRYS_SHOT_EVERY frames, AS THE WINDOW SHOWS
#
# Then it prints the headless replay command, which is the useful half: the
# window is for finding the artifact, the replay is for measuring it.
#
# Environment knobs, all optional:
#
#   CRYS_UNLIMITED  1 runs until you CLOSE THE WINDOW, ignoring CRYS_FRAMES and
#                   omitting --exit-after          (default 1; set 0 for a cap)
#   CRYS_SHOT_EVERY PRESENT every N frames          (default 10)
#   CRYS_SCALE      window scale for the capture    (default 1; raise to 2 if
#                   272x256 is awkward to play; the PNGs get ~4x the bytes)
#   CRYS_FRAMES     frame cap, used only when CRYS_UNLIMITED=0 (default 2000)
#   CRYS_LAUNCHER   1 keeps the recomp-ui launcher; 0 skips it  (default 0)
#   CRYS_UNCAPPED   1 runs as fast as the machine can   (default 0, frame-paced)
#
# CRYS_SHOT_EVERY is 10 rather than the sibling project's 1 because unlimited is
# now the DEFAULT here: a playthrough that reaches gameplay is tens of thousands
# of frames, and one PNG per frame of that is tens of thousands of files and
# gigabytes in tmp/. Use CRYS_SHOT_EVERY=1 for a short capped capture when you
# want every frame. Raising WindowScale has its own cost, and it is a READBACK
# cost rather than a file-size one -- see the pin-the-resolution note below.
#
# WHY --ram-init zeros is passed HERE and not only in the replay: the flag does
# not imply headless, so the windowed run can take it too -- and it must, or the
# recording is one sample of a random boot and the replay is a different run.
# Crystalis generates dungeons and loot from an RNG in RAM, so without zeros the
# vector will not reproduce, and that reads as "the artifact did not reproduce"
# rather than as the mistake it is.
set -e
cd "$(dirname "$0")/.."

NAME="${1:-}"
if [ -z "$NAME" ]; then
    echo "usage: tools/play_record.sh <name> [frames]" >&2
    echo "       see the header comment for the CRYS_* knobs" >&2
    exit 2
fi
FRAMES="${2:-${CRYS_FRAMES:-2000}}"
UNLIMITED="${CRYS_UNLIMITED:-1}"
SHOT_EVERY="${CRYS_SHOT_EVERY:-10}"
SCALE="${CRYS_SCALE:-1}"
LAUNCHER="${CRYS_LAUNCHER:-0}"
UNCAPPED="${CRYS_UNCAPPED:-0}"

# --uncapped is rejected by the engine unless --exit-after is positive, so the
# two are mutually exclusive. Fail here rather than let the run die with a
# message the player is unlikely to connect to their inputs.
if [ "$UNCAPPED" = "1" ] && [ "$UNLIMITED" = "1" ]; then
    echo "play_record: CRYS_UNCAPPED=1 needs CRYS_UNLIMITED=0 (--uncapped requires" >&2
    echo "             a positive --exit-after limit)" >&2
    exit 2
fi

ROM="roms/Crystalis (USA, Europe).nes"
GAME="./build-cycle/nes_game"
OUT="tmp/$NAME"

if [ ! -f "$ROM" ]; then
    echo "play_record: no ROM at $ROM" >&2
    exit 1
fi
if [ ! -x "$GAME" ]; then
    echo "play_record: $GAME not built -- run ./build_and_run.sh once first" >&2
    exit 1
fi

mkdir -p "$OUT"

# Clear only what this script writes, so re-running the same name cannot leave
# last run's screenshots interleaved with this one's -- a half-old, half-new
# frame sequence is worse than either, because it looks like a real artifact.
rm -f "$OUT"/w_*.png "$OUT"/trace.log "$OUT"/repro.input

# PIN THE RESOLUTION, or the screenshots make the game run in slow motion.
#
# The windowed --present-out path is SDL_RenderReadPixels on the RENDERER plus a
# PNG encode. At a large WindowScale that is a 1080p frame every presented
# frame, and encoding 2M pixels costs far more than the 16.6 ms frame budget, so
# the pacing loop keeps taking its "fell behind, don't try to catch up" fallback
# and the whole run drops to about 2/3 speed, with the audio, because audio is
# generated per emulated frame. It also gets worse as the run goes on, because
# the dirty-page writeback queue fills.
#
# At 1x the same shot is affordable. So this derives a config that pins the
# display keys and changes nothing else -- in particular Player1Source, because
# player 1 is the KEYBOARD and player 2 is the controller: a config that loses
# that records the whole session on port 2, and the run looks like it worked.
if [ -f build-cycle/config.ini ]; then
    sed -e "s/^WindowScale = .*/WindowScale = $SCALE/" \
        -e 's/^Fullscreen = .*/Fullscreen = 0/' \
        -e 's/^VSync = .*/VSync = 0/' \
        build-cycle/config.ini > "$OUT/config.ini"
else
    echo "play_record: build-cycle/config.ini not found -- run ./build_and_run.sh once" >&2
    echo "             first so the window has written its defaults." >&2
    exit 1
fi

if [ "$UNLIMITED" = "1" ]; then
    echo "=== $NAME: UNLIMITED (no --exit-after) ==="
else
    echo "=== $NAME: $FRAMES frames ==="
fi
echo "    vector  -> $OUT/repro.input"
echo "    trace   -> $OUT/trace.log"
echo "    shots   -> $OUT/w_<frame>.png (every $SHOT_EVERY)"
echo
echo "Play. Close the window (or let --exit-after stop it) when you have it."
echo
if [ "$UNLIMITED" = "1" ]; then
    # Dropping --exit-after is safe for the vector: crys_rec_write fflushes every
    # line, and the "# N frames, M input steps" trailer a replay needs is written
    # by crys_rec_close(), which runs from the DESTRUCTOR -- the one place that
    # fires on a window close as well as on --exit-after. So close the window
    # normally and the vector is complete. What must NOT happen is SIGKILL, which
    # skips the destructor and leaves a vector with no frame count, which then
    # replays too little or too much and reads as "the artifact did not
    # reproduce".
    echo "No frame limit: close the window when you have it. Close it with the"
    echo "window button or a quit key -- do NOT SIGKILL it, or the vector loses"
    echo "its frame count and the replay covers the wrong number of frames."
    echo
fi

# The windowed --present-out captures the RENDERER, so these PNGs are at window
# size, not at the presented width. They are for seeing it happen; the replay
# below writes the canonical images.
#
# stdout AND stderr both go to the log, not just stderr. That looks redundant
# until you run this under xvfb, which ends its exec with `"$@" 2>&1` and so
# overrides a plain `2> file` -- the trace goes to the terminal and the log comes
# out empty, which is a trace that silently measured nothing.
ARGS=( "$ROM"
  --config "$OUT/config.ini"
  --ram-init zeros
  --record-input "$OUT/repro.input"
  --present-out "$OUT/w_" --present-every "$SHOT_EVERY" )
if [ "$UNLIMITED" != "1" ]; then ARGS+=( --exit-after "$FRAMES" ); fi
if [ "$UNCAPPED" = "1" ]; then ARGS+=( --uncapped ); fi

set +e
CRYS_TRACE=1 NESRECOMP_NO_LAUNCHER=$( [ "$LAUNCHER" = "1" ] && echo 0 || echo 1 ) \
  "$GAME" "${ARGS[@]}" > "$OUT/trace.log" 2>&1
RC=$?
set -e

if [ ! -s "$OUT/repro.input" ]; then
    echo
    echo "play_record: no vector written -- see $OUT/trace.log" >&2
    exit 1
fi

# The frame count is on the vector's trailer line; --frames must match it or the
# replay covers a different number of frames than the recording did. That line is
# a COMMENT ("# 200 frames, 41 input steps"), so do not anchor on ^ alone --
# `set -e` would kill the script silently and the run would look like it worked
# with no summary.
#
# Anchor on `^# ` plus a DIGIT, and take the FIRST match, not the last: the
# script appends a comment block below this that contains the phrase in prose, so
# an unanchored tail reads THAT number and replays the wrong length.
REC_FRAMES=$(grep -oE '^# [0-9]+ frames' "$OUT/repro.input" | head -1 | grep -oE '[0-9]+' || true)
REC_STEPS=$(grep -oE '^# [0-9]+ frames, [0-9]+ input steps' "$OUT/repro.input" | head -1 | grep -oE '[0-9]+ input' | grep -oE '^[0-9]+' || true)
: "${REC_FRAMES:=$FRAMES}"
: "${REC_STEPS:=?}"

cat >> "$OUT/repro.input" <<EOF
#
# --- replay (what this capture was) ---
#
#   cd "$PWD" && CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
#       --frames $REC_FRAMES --input $OUT/repro.input --ram-init zeros \\
#       --present-out $OUT/r_ --present-every 1
#
# --ram-init zeros is REQUIRED on the replay, not a nicety: the recording took
# it too, and Crystalis rolls its dungeons and loot from an RNG in RAM, so
# without it the two sides diverge within seconds of the first roll and every
# later frame is noise.
#
# Until a co-simulation harness exists to confirm it, ANALYSE THE CAPTURE IN
# PLACE: trace.log is the ground truth for what was on screen and w_*.png is
# what it looked like.
EOF

echo
echo "=== recorded $REC_FRAMES frames, $REC_STEPS input steps (exit $RC) ==="
grep -E "^crys:" "$OUT/trace.log" || true
echo
echo "Replay it with:"
echo "  CRYS_TRACE=1 ./build-cycle/nes_game \"$ROM\" \\"
echo "      --frames $REC_FRAMES --input $OUT/repro.input --ram-init zeros \\"
echo "      --present-out $OUT/r_ --present-every 1 2> $OUT/replay.log"