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
#   mods/         a private snapshot of the mod catalog, so a replay does not
#                 read build-cycle/mods -- which the window uses and cannot be
#                 pointed away from, and the headless host ignores without
#                 --mods-root. Without this the anchored replay is not the same
#                 configuration as the capture (see the pin below).
#   state.bin     a save state at CRYS_ANCHOR, so the run can be REPLAYED rather
#                 than merely re-executed
#   probe.bin     a second save state, CRYS_ANCHOR_PROBE frames later: the machine
#                 the replay has to come back to, as a file to compare
#   anchor.json   the frame numbers, so nothing downstream recomputes them
#   anchor.log    what the anchor helper had to say
#
# Then it prints the headless replay command, which is the useful half: the
# window is for finding the artifact, the replay is for measuring it.
#
# WHY THERE IS A SAVE STATE AND NOT ONLY A VECTOR
# ------------------------------------------------
# This game is random -- dungeons and loot placement come out of an RNG in RAM --
# and a vector does not carry a run, it carries the INPUTS to one. AGENTS.md's
# standing warning is that a headless replay of a recorded windowed vector may not
# reproduce it ("Do not assume a headless replay of a windowed capture reproduces
# it"), and this repo has never re-derived that finding, so a replay is something
# to re-measure rather than to trust.
#
# A save state pins the whole machine at one frame -- CPU, RAM, PPU, mapper, APU,
# the host's frame counter, the mods' records -- so the game's RNG, which is
# ordinary guest RAM, is pinned with the rest. Loading it makes the headless
# replay BE the windowed run from that frame on.
#
# VERIFIED HERE, so neither half of this is an assumption. The engine side,
# headlessly: `--save-state 59` records frame 60 (the flag saves AFTER frame M
# ran) and `--load-state` plus two more frames is byte-identical to never
# stopping. The gate side, through a window: three captures anchored at 2400 came
# back at window frames 2403, 2405 and 2405 -- the frame you ask for is not the
# frame you get, and not by a constant either -- and a replay loaded from each,
# probed 9 frames on, matched its window byte for byte in EVERY guest and mod
# chunk. THREE captures, ONE gap, all on the title screen: do not read 9 as a
# horizon or 2400 as a good frame. See tools/state/README.md.
#
# What it does not give you: everything BEFORE the anchor is still a different
# run, and our own mods put nothing in the save state (CycHostExtras has no
# savestate hook and src/crys_host_extras.c registers none), so a mod's own
# records arrive empty and rebuild over the first frame or two.
#
# Environment knobs, all optional:
#
#   CRYS_UNLIMITED  1 runs until you CLOSE THE WINDOW, ignoring CRYS_FRAMES and
#                   omitting --exit-after          (default 1; set 0 for a cap)
#   CRYS_SHOT_EVERY PRESENT every N frames          (default 10)
#   CRYS_SCALE      window scale for the capture    (default 1, but 2 when
#                   widescreen is on: at scale 1 the window drawable can
#                   come up 1px short of the 394px texture (393), the
#                   engine falls back to fractional fit, and SDL drops
#                   source column 196 -- a 1px seam that shears whatever
#                   crosses it, measured live20 frames 2663-2665. Raise
#                   to 2 manually if 272x256 is awkward to play; the
#                   PNGs get ~4x the bytes)
#                   This is a real parameter of the capture, not a nudge: the
#                   window's config is written from scratch per run (see below)
#                   rather than derived from build-cycle/config.ini, so nothing
#                   the launcher or the in-game menu does can change a later
#                   capture behind your back.
#   CRYS_FRAMES     frame cap, used only when CRYS_UNLIMITED=0 (default 2000)
#   CRYS_VECTOR     replay a recorded `--input` schedule through the WINDOW
#                   instead of waiting for a human (default: off, play it
#                   yourself). The window is where a capture has to be made
#                   (AGENTS.md: a headless replay may be a different machine), so
#                   an unattended capture has to be a WINDOWED one -- and this is
#                   also how the anchor is checked without a person in the loop.
#
#                     CRYS_VECTOR=tas/vectors/crys_playthrough.input \
#                     CRYS_ANCHOR=2600 tools/play_record.sh anchor-check 2900
#
#                   Unlike --virtual-pad this does NOT go through the bindings:
#                   cyc_host_window_replay writes the NES controller bytes
#                   directly, so Player1Source is irrelevant here. That is what
#                   makes it usable for a gate; a --virtual-pad replay needs
#                   Player1Source = 2 or the guest sees nothing at all.
#   CRYS_TCP        port for the host's debug server, so a tap can sample the
#                   RUNNING WINDOW's RAM (default: off unless CRYS_ANCHOR is on).
#                   The windowed host has no --frame-log -- that is the headless
#                   host -- so capturing RAM where it was made means asking the
#                   live window over this port. Worth it whenever the question is
#                   about machine state: a headless replay of this vector may be
#                   a DIFFERENT machine (see the replay note this script
#                   appends), so a diff taken there may be a diff of the wrong
#                   thing.
#   CRYS_ANCHOR      frame to write state.bin at (default 2400; 0 = off).
#                   2400 is not arbitrary: the title screen and its START cursor
#                   are up from ~2200 (docs/research.md §2), so it is early enough
#                   to pin the machine before the interesting part and late
#                   enough that input can do something at all. Lower it to study
#                   the intro, higher it to shorten the anchored tail.
#                   The frame you ASK for is not the frame you GET: the window
#                   dispatches the request on a later host loop than the ping
#                   that preceded it. anchor.json holds the frame the server
#                   reported, and every later number is derived from that one.
#   CRYS_ANCHOR_PROBE  frames after the anchor to take a SECOND save state at, so
#                   the anchor can be CHECKED rather than merely taken.
#                   DEFAULT 0 (off) -- a measured choice on the sibling project,
#                   not laziness: two save states cannot be taken a few frames
#                   apart on a 16.6 ms host loop, so a probe may never reach the
#                   window where the machines still agree. A check that reports
#                   drift every single time is not a gate, it is noise, and a
#                   capture that prints a red verdict by default teaches you to
#                   ignore it.
#
#                   Turn it on when the drift is the question:
#                     CRYS_ANCHOR_PROBE=9 tools/play_record.sh name
#
#                   It is a state and not a RAM dump because a dump cannot be
#                   labelled honestly: `ping` then `read_ram` is two round trips
#                   inside a 16.6 ms frame, so the RAM belongs 2-3 frames past
#                   the label. A save state REPLIES with the frame it saved at,
#                   so both frame numbers are authoritative.
#   CRYS_ANCHOR_PORT  port for the anchor helper (default 9091).
#                   ONE CLIENT AT A TIME: the host's debug server holds a single
#                   connection (cyc_tcp.c: s_client), so this cannot share a port
#                   with a RAM tap. If CRYS_TCP is set, that port is used and you
#                   get a warning; run the tap after the anchor has been taken,
#                   or give the anchor its own port here.
#   CRYS_EXTRA      any other nes_game flags for the WINDOWED run, e.g.
#                   CRYS_EXTRA="--crop game"
#                   Passed through verbatim, and appended to EVERY printed
#                   replay command. That second half is the point, and it is not
#                   a convenience: a capture and the run measured from it that
#                   differ by a flag nothing printed are two machines for a
#                   reason you cannot see. It is how a flag reaches a capture at
#                   all without a config file -- the in-game menus are mouse
#                   widgets no script can drive, and pointing --config at an ini
#                   you have to keep somewhere is how a capture ended up
#                   silently falling back to build-cycle/config.ini's
#                   WindowScale = 3, the measured slow-motion case.
#
#                   Split on whitespace, so a flag whose value contains a space
#                   cannot be passed this way. Later wins: extras are appended
#                   after this script's own flags, so an extra can override one.
#                   --ram-init is REFUSED here -- a capture taken with anything
#                   but zeros cannot be replayed (see below), and letting an
#                   extra change it would produce exactly that silently.
#
#                   One shape that works through here:
#                   CRYS_EXTRA="--cheat 03C1:FF" arms a cheat for the capture
#                   (cheats write guest RAM, so a capture taken with one armed
#                   is a different machine -- which is exactly why it is
#                   printed on every replay command). Anything the binary
#                   does not recognise stops it with "unknown argument" and
#                   exit 2, which surfaces here as "no vector written".
#   CRYS_LAUNCHER   1 keeps the recomp-ui launcher; 0 skips it  (default 0)
#   CRYS_UNCAPPED   1 runs as fast as the machine can   (default 0, frame-paced)
#   CRYS_MODS       which mods are on: a comma/space list of feature ids
#                   (crop-overscan, widescreen, crt, upscaler,
#                   ppu-overclock, remove-sprite-limit, diorama). Options
#                   beyond widescreen's aspect/redraw_edges use their
#                   manifest defaults in captures. The script GENERATES the
#                   catalog state.toml from this list and writes it to both
#                   the capture's private mods/ and build-cycle/mods/ before
#                   the run -- the windowed host reads the latter and rewrites
#                   it on exit, so without this a capture silently inherits
#                   whatever the last session left selected (the port of the
#                   sibling project's SDB_MODS, 2026-12-09).
#                     (unset) / CRYS_MODS=  none -- stock presentation (4:3,
#                                         native columns incl. the left-fill
#                                         stripe, no crop, no wide canvas)
#                     CRYS_MODS=crop-overscan
#                                         the 248x222 crop at stock width
#                     CRYS_MODS=widescreen  wide canvas (aspect below)
#   CRYS_ASPECT     widescreen aspect when CRYS_MODS enables it: stock |
#                   16:9 | 21:9 | 32:9          (default 16:9)
#   CRYS_REDRAW_EDGES  on|off: repaint the native picture's flickering
#                   entering-edge art columns from the decode (the
#                   widescreen feature's redraw_edges option; default on)
#   CRYS_LOAD_STATE path to a save state (e.g. the F9 slot
#                   build-cycle/saves/<rom>.cycstate, or a capture's
#                   state.bin) loaded in the window at start (over TCP --
#                   the --load-state CLI flag forces the headless host),
#                   so a capture can begin mid-game (in town, say)
#                   instead of at power-on.
#                   The recorded vector's frame stamps are shifted by the
#                   state's own frame counter (u32 at file offset 28) before
#                   the trailer is appended, and the printed replay carries
#                   --load-state, so the capture reproduces headlessly.
#                   CRYS_ANCHOR then refers to the ENGINE frame counter
#                   (loaded frame + session frames); an anchor at or below
#                   the loaded frame is disabled with a note.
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
VECTOR="${CRYS_VECTOR:-}"
TCP="${CRYS_TCP:-}"
EXTRA="${CRYS_EXTRA:-}"

# Every feature the catalog ships, in catalog order. Written out rather than
# scraped from the manifests so a typo in CRYS_MODS fails here with a usable
# message (the sibling project's SDB_MODS shape, ported 2026-12-09).
FEATURES=(crop-overscan widescreen crt upscaler ppu-overclock remove-sprite-limit diorama)
feat_pkg() {
    case "$1" in
        crop-overscan) echo crystalis.overscan-crop ;;
        widescreen)    echo crystalis.widescreen ;;
        crt)           echo crystalis.crt ;;
        upscaler)      echo crystalis.upscaler ;;
        ppu-overclock) echo crystalis.ppu-overclock ;;
        remove-sprite-limit) echo crystalis.remove-sprite-limit ;;
        diorama)       echo crystalis.diorama ;;
        *) return 1 ;;
    esac
}

# CRYS_MODS is the whole of "which mods are on". Unset means STOCK: no mod
# is on unless a capture asks for it by name. (Previously the selection was
# inherited silently from shared state.toml -- whatever the last session
# left behind -- which is how captures ran widescreen without saying so.)
WANT="${CRYS_MODS-}"
MODS_ON=""
for tok in ${WANT//,/ }; do
    [ -n "$tok" ] || continue
    if ! feat_pkg "$tok" >/dev/null; then
        echo "play_record: CRYS_MODS names no feature '$tok'." >&2
        echo "             valid: ${FEATURES[*]} (or empty for stock)" >&2
        exit 2
    fi
    case " $MODS_ON " in *" $tok "*) ;; *) MODS_ON="$MODS_ON $tok" ;; esac
done
MODS_ON="${MODS_ON# }"

# Widescreen defaults to scale 2 unless CRYS_SCALE was set explicitly:
# at scale 1 the window drawable can be 1px short of the texture and
# fractional scaling drops a source column (see CRYS_SCALE above).
if [ -z "${CRYS_SCALE:-}" ]; then
    case " $MODS_ON " in *" widescreen "*) SCALE=2 ;; esac
fi

ASPECT="${CRYS_ASPECT:-16:9}"
case "$ASPECT" in
    stock|16:9|21:9|32:9) ;;
    *)
        echo "play_record: CRYS_ASPECT=$ASPECT is not an aspect." >&2
        echo "             valid: stock 16:9 21:9 32:9" >&2
        exit 2 ;;
esac

REDRAW_EDGES="${CRYS_REDRAW_EDGES:-on}"
case "$REDRAW_EDGES" in
    on|off) ;;
    *)
        echo "play_record: CRYS_REDRAW_EDGES=$REDRAW_EDGES is not on|off." >&2
        exit 2 ;;
esac

# CRYS_LOAD_STATE: start the window from a save state instead of power-on.
# The recorder stamps session-relative frames (its own counter from 0), but
# a replay must start from the same state at the same engine counter, so
# after recording the script shifts every stamp by the state's frame
# counter (little-endian u32 at file offset 28 of the .cycstate header --
# verified against anchor states: town_ws 4004, town_and_outside 2403).
LOAD_STATE="${CRYS_LOAD_STATE:-}"
LOAD_FRAME=0
LOAD_STATE_ARG=""
if [ -n "$LOAD_STATE" ]; then
    if [ ! -f "$LOAD_STATE" ]; then
        echo "play_record: CRYS_LOAD_STATE names no file: $LOAD_STATE" >&2
        exit 2
    fi
    LOAD_FRAME=$(od -An -tu4 -j 28 -N 4 "$LOAD_STATE" | tr -d ' ')
    case "$LOAD_FRAME" in
        ''|*[!0-9]*)
            echo "play_record: cannot read the frame counter from $LOAD_STATE" >&2
            exit 2 ;;
    esac
    LOAD_STATE_ARG="--load-state $LOAD_STATE"
fi

# --ram-init is refused in CRYS_EXTRA, and that is the sharpest trap in this
# script rather than a policy. The recording takes `--ram-init zeros` and the
# replay MUST take it too: Crystalis rolls its dungeons and loot from an RNG in
# RAM, so a capture under any other power-on pattern is a capture that cannot be
# reproduced -- and the failure is not an error, it is a run that looks fine.
# Extras are appended last and so can override a flag above; this is the one
# override that must not exist.
case " $EXTRA " in
    *" --ram-init "*|*" --ram-init="*)
        echo "play_record: CRYS_EXTRA must not carry --ram-init. This script" >&2
        echo "             passes --ram-init zeros and a replay has to match it;" >&2
        echo "             Crystalis rolls its dungeons and loot from an RNG in" >&2
        echo "             RAM, so a capture taken any other way does not" >&2
        echo "             reproduce. Run the capture under the default." >&2
        exit 2 ;;
esac

# The anchor. Note the `-` and not `:-`, because CRYS_ANCHOR=0 has to mean "no
# state" and ${VAR:-default} fires on an empty string as well as an unset one,
# so it would silently capture a state anyway.
ANCHOR="${CRYS_ANCHOR-2400}"
ANCHOR_PROBE="${CRYS_ANCHOR_PROBE-0}"
ANCHOR_PORT="${CRYS_ANCHOR_PORT:-9091}"

for kv in "CRYS_ANCHOR:$ANCHOR" "CRYS_ANCHOR_PROBE:$ANCHOR_PROBE" "CRYS_ANCHOR_PORT:$ANCHOR_PORT"; do
    case "${kv#*:}" in
        ''|*[!0-9]*)
            echo "play_record: ${kv%%:*} wants a whole number, got '${kv#*:}'" >&2
            exit 2 ;;
    esac
done

# One debug server, one client at a time (cyc_tcp.c). Sharing a port with a RAM
# tap would have them fight over the socket, and the loser is whichever one the
# project notices least -- so say it rather than let it look like a flaky tap.
if [ "$ANCHOR" != "0" ] && [ -n "$TCP" ] && [ "$TCP" != "$ANCHOR_PORT" ]; then
    echo "    note: CRYS_TCP=$TCP is also the anchor's port. The host's debug"
    echo "          server holds ONE connection, so a RAM tap cannot run"
    echo "          alongside the anchor. Start the tap after the anchor is"
    echo "          taken, or set CRYS_ANCHOR_PORT to something else."
fi
# A fixed-length run knows its own length, so an anchor past the end is caught
# here rather than reported as a failure after a capture that was perfectly
# good. UNLIMITED cannot know, so it is left to the helper's exit code.
# This runs BEFORE the port defaulting below: zeroing ANCHOR after TCP had been
# assigned leaves a listening socket and a "start a RAM tap here" prompt for a
# run that has no anchor to take.
if [ "$ANCHOR" != "0" ] && [ "$UNLIMITED" != "1" ] && [ "$ANCHOR" -ge "$FRAMES" ]; then
    echo "play_record: CRYS_ANCHOR=$ANCHOR is past the end of a $FRAMES-frame run," >&2
    echo "             so there would be no anchor. Lower it, raise the frame" >&2
    echo "             count, or CRYS_ANCHOR=0 to stop asking." >&2
    ANCHOR=0
fi

# With a loaded state the engine counter starts at LOAD_FRAME, so an anchor
# at or below it is already in the past: disable it rather than wait forever.
if [ -n "$LOAD_STATE" ] && [ "$ANCHOR" != "0" ] && [ "$ANCHOR" -le "$LOAD_FRAME" ]; then
    echo "play_record: CRYS_ANCHOR=$ANCHOR is at or below the loaded state's"
    echo "             frame $LOAD_FRAME, so there is no anchor to take. Disabled."
    ANCHOR=0
fi

# The anchor needs the debug server, so it gets a port. Only then: with
# CRYS_ANCHOR=0 the window must not open a port it never used to, or "no anchor"
# quietly becomes "a listening socket nobody is using".
if { [ "$ANCHOR" != "0" ] || [ -n "$LOAD_STATE" ]; } && [ -z "$TCP" ]; then TCP="$ANCHOR_PORT"; fi

if [ -n "$VECTOR" ] && [ ! -f "$VECTOR" ]; then
    echo "play_record: CRYS_VECTOR names no file: $VECTOR" >&2
    exit 2
fi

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
# The anchor files are in the same line for the same reason and more sharply: a
# leftover state.bin replays as this run's anchor and answers questions about a
# session that is gone.
rm -f "$OUT"/w_*.png "$OUT"/trace.log "$OUT"/repro.input \
      "$OUT"/state.bin "$OUT"/probe.bin "$OUT"/replay.bin \
      "$OUT"/anchor.json "$OUT"/anchor.log

# PIN THE MOD CATALOG, or the anchor gate can never go green.
#
# The two hosts disagree about mods in a way that is invisible until it is not:
# the WINDOW reads <exe dir>/mods unconditionally and with no way to point it
# anywhere else (cyc_sdl.c: exe_path(mods, ...), no flag), while the HEADLESS
# host reads nothing at all unless it is given --mods-root (cyc_session.c: `if
# (!root) return true;`). So a windowed capture runs with whatever
# build-cycle/mods/state.toml selects, and the replay command this script prints
# -- which had no --mods-root -- runs with NO mods.
#
# Measured, not argued: with the widescreen feature on, the window's state is
# 449508 bytes and a bare replay's is 326548, because the windowed state carries
# a 122952-byte `MOD ` chunk (`cyc.background`) that the replay has no source
# for. state_check.py reports that as DIFFERENT SIZE, every run, forever -- a red
# that means "these two were not configured alike" and is read as "the anchor
# drifted".
#
# So snapshot the catalog and put THAT on the replay. build-cycle/mods is shared
# mutable state: a replay that read it live would change meaning the moment
# anyone flipped a feature, which is the same trap as re-running this script over
# one capture's screenshots. Only snapshot it if there is a catalog: a
# nonexistent --mods-root is an error, and a capture with no mods must replay
# with no --mods-root.
MODS_ARG=""
if [ -d build-cycle/mods ]; then
    rm -rf "$OUT/mods"
    cp -a build-cycle/mods "$OUT/mods"
    MODS_ARG="--mods-root $OUT/mods"

    # GENERATE the selection from CRYS_MODS instead of inheriting whatever
    # the last session left in shared state (the sibling's SDB_MODS shape).
    # [feature.values] binds to the [[feature]] declared IMMEDIATELY above
    # it, so the widescreen aspect table is emitted directly beneath its
    # feature -- and a DISABLED feature gets no values table at all, or the
    # table would bind to the NEXT feature and be silently dropped.
    {
        echo "format_version = 1"
        echo
        for f in "${FEATURES[@]}"; do
            echo "[[package]]"
            echo "id = \"$(feat_pkg "$f")\""
            echo "version = \"1.0.0\""
            echo
        done
        for f in "${FEATURES[@]}"; do
            echo "[[feature]]"
            echo "package_id = \"$(feat_pkg "$f")\""
            echo "id = \"$f\""
            case " $MODS_ON " in
                *" $f "*)
                    echo "enabled = true"
                    if [ "$f" = widescreen ]; then
                        echo
                        echo "[feature.values]"
                        echo "aspect = \"$ASPECT\""
                        echo "redraw_edges = \"$REDRAW_EDGES\""
                    fi ;;
                *) echo "enabled = false" ;;
            esac
            echo
        done
    } > "$OUT/mods/state.toml"

    # The WINDOWED host ignores --mods-root: it reads the catalog beside the
    # executable (build-cycle/mods) and REWRITES that file on exit with
    # whatever it thought the state was. So the private copy above is not
    # what a windowed capture reads -- this is, and it is whatever the last
    # run left behind unless the script writes it every time. Write ours
    # there too, before the run: the selection is the script's every time,
    # and the "mods on:" line below is the check that it took.
    cp "$OUT/mods/state.toml" build-cycle/mods/state.toml
fi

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
# At 1x the same shot is affordable.
#
# THE CONFIG IS WRITTEN FROM SCRATCH, NOT DERIVED. This used to be
#   sed ... build-cycle/config.ini > "$OUT/config.ini"
# which pinned three keys and inherited every other one -- and build-cycle/
# config.ini is owned by the launcher, which rewrites it, and by the in-game menu
# (cyc_sdl.c: save_settings on exit and on every menu change). So a capture
# silently depended on shared mutable state that nothing in the capture recorded.
# Toggle LinearFilter in the launcher once and every LATER capture is a different
# picture, for a reason that has nothing to do with the game -- and CRYS_SCALE
# being a parameter of the capture is exactly the claim this undoes.
#
# On this checkout the derived config was worse than theoretical: the shipped
# build-cycle/config.ini carries WindowScale = 3, Fullscreen = 1 and
# HdPackEnabled = 1. The first two the sed corrected; the third it did not know
# about, and it is the one that changes the captured image directly -- an HD
# texture pack present on the machine would have altered every capture.
#
# So every key the capture depends on is pinned here, explicitly, and nothing is
# inherited. What is NOT listed -- Player1Source and the bindings -- comes from
# cyc_bindings_default (cyc_input.c), which is already the arrangement the old
# derivation was preserving: source[0] = 1, source[1] = 2, player 1 on the
# KEYBOARD, A=Z B=X Select=\ Start=Return arrows. Losing Player1Source was the
# trap here -- a config without it records the whole session on port 2 while the
# guest sees nothing -- and it cannot happen now, because the default IS 1.
#
# NO VSync KEY, and that is not an oversight. There is no VSync setting at this
# engine pin: grep finds `VSync` nowhere in runner/cyc/, only in SDL2's own
# headers. The old sed carried a line for it that never matched a key, so it
# pinned nothing and looked like it had. Do not add it back on the assumption
# that a line in a file is a setting -- check cyc_settings.c.
#
# The file you find in tmp/<name>/ afterwards is LONGER than this: the host saves
# the whole settings set on exit, so these pins sit at the top and every default
# the host filled in is spelled out below them. That is worth having -- the
# capture then records the complete machine it was made on, rather than the
# handful of keys somebody remembered to pin. It is also why this script no
# longer requires build-cycle/config.ini to exist at all.
cat > "$OUT/config.ini" <<EOF
[Display]
WindowScale = $SCALE
Fullscreen = 0
IntegerScale = 1
LinearFilter = 0
HdPackEnabled = 0
EOF

if [ "$UNLIMITED" = "1" ]; then
    echo "=== $NAME: UNLIMITED (no --exit-after) ==="
else
    echo "=== $NAME: $FRAMES frames ==="
fi
echo "    vector  -> $OUT/repro.input"
if [ "$ANCHOR" != "0" ]; then
    if [ "$ANCHOR_PROBE" = "0" ]; then
        echo "    anchor  -> $OUT/state.bin at frame $ANCHOR (no probe: CRYS_ANCHOR_PROBE=0)"
    else
        echo "    anchor  -> $OUT/state.bin at frame $ANCHOR, probe +$ANCHOR_PROBE"
    fi
fi
echo "    trace   -> $OUT/trace.log"
echo "    shots   -> $OUT/w_<frame>.png (every $SHOT_EVERY)"
echo "    mods on: ${MODS_ON:-none (stock)}"
if [ -n "$LOAD_STATE" ]; then
    echo "    load    -> $LOAD_STATE (engine frame $LOAD_FRAME; vector stamps shifted by it)"
fi
if [ "$ANCHOR" != "0" ]; then
    echo "    tcp     -> 127.0.0.1:$TCP (the anchor helper; it connects and waits)"
elif [ -n "$TCP" ]; then
    echo "    tcp     -> 127.0.0.1:$TCP (the window's debug server)"
    echo
    echo "One client at a time. This repo has no RAM tap yet, so connect with"
    echo "your own client; the protocol is JSON lines, one object per command"
    echo "(external/nesrecomp/runner/cyc/cyc_tcp.h, and the sibling project's"
    echo "tools/cheats/ram_tap.py is a working one)."
    echo
fi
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
if [ "$UNLIMITED" != "1" ]; then
    # --exit-after counts ENGINE frames; with a loaded state the counter
    # starts at LOAD_FRAME, so the cap is LOAD_FRAME + requested frames.
    ARGS+=( --exit-after "$((LOAD_FRAME + FRAMES))" )
fi
if [ "$UNCAPPED" = "1" ]; then ARGS+=( --uncapped ); fi
if [ -n "$TCP" ]; then ARGS+=( --tcp "$TCP" ); fi
# NOTE: no --load-state here. That flag forces the HEADLESS host at parse
# time (cyc_host.c: load_state sets headless=true), so a windowed capture
# loads the state over TCP instead (tools/state/state_load.py, below) --
# the same path as the F9 key.
# --window-input, not --virtual-pad: the first writes the NES controller bytes
# through cyc_host_window_replay, so it needs no bindings and no physical pad.
# The second injects SDL events and would be dropped by a keyboard-bound port 1.
if [ -n "$VECTOR" ]; then
    ARGS+=( --window-input "$VECTOR" )
    echo "    vector  -> $VECTOR (played through the window, unattended)"
    echo
fi

# Extras LAST, so an explicit one can override a default this script chose.
# Split on whitespace into an array rather than word-splitting a string in place,
# so a glob in a path is not expanded and an empty value adds nothing at all.
EXTRA_CONT=""
if [ -n "$EXTRA" ]; then
    read -ra EXTRA_ARGV <<< "$EXTRA"
    ARGS+=( "${EXTRA_ARGV[@]}" )
    # And the same string, leading-space-prefixed, for the replay commands below.
    EXTRA_CONT=" $EXTRA"
    echo "    extra   -> $EXTRA"
    echo
fi

# The anchor helper starts FIRST and waits for the port, so the two do not have
# to be started in a particular order -- and starting it first is what makes the
# anchor land early enough to be worth having. It holds the host's single TCP
# client slot until it has what it asked for, which is why it cannot share a port
# with a RAM tap.
ANCHOR_PID=""
LOAD_PID=""
if [ -n "$LOAD_STATE" ] || [ "$ANCHOR" != "0" ]; then
    # venv/bin/python3, not bare python3: one interpreter for tools/ (AGENTS.md).
    if [ ! -x venv/bin/python3 ]; then
        echo "play_record: venv/bin/python3 not found -- run ./setup.sh once" >&2
        echo "             first, or set CRYS_ANCHOR=0 to capture without an" >&2
        echo "             anchor." >&2
        exit 1
    fi
    if [ -n "$LOAD_STATE" ] && [ "$ANCHOR" != "0" ]; then
        # ONE background job, load first: the two helpers must not race for
        # the host's single TCP client slot, and the load has to land before
        # the anchor's frame arrives.
        ( venv/bin/python3 tools/state/state_load.py --port "$TCP" --path "$LOAD_STATE" && \
          venv/bin/python3 tools/state/state_anchor.py --port "$TCP" --frame "$ANCHOR" \
            --probe "$ANCHOR_PROBE" --out "$OUT" ) > "$OUT/anchor.log" 2>&1 &
        ANCHOR_PID=$!
    elif [ -n "$LOAD_STATE" ]; then
        venv/bin/python3 tools/state/state_load.py --port "$TCP" --path "$LOAD_STATE" \
            > "$OUT/load.log" 2>&1 &
        LOAD_PID=$!
    else
        venv/bin/python3 tools/state/state_anchor.py --port "$TCP" --frame "$ANCHOR" \
            --probe "$ANCHOR_PROBE" --out "$OUT" > "$OUT/anchor.log" 2>&1 &
        ANCHOR_PID=$!
    fi
    # If the script dies now the helper would outlive it and keep the port, so
    # the trap is armed before the wait rather than after it.
    trap 'kill $ANCHOR_PID $LOAD_PID 2>/dev/null || true' EXIT
fi

set +e
# TRACE defaults to 1 (the scroll summary) and is overridable, because level 2's
# per-frame CSV over all 240 scanlines is the instrument for "did the camera pan
# continuously across this, or did the game load a different screen?" -- and
# "how many frames scrolled past column 255, first at frame N" is exactly the
# discontinuity a screen change leaves behind. Default is unchanged.
TRACE="${CRYS_TRACE:-1}"
CRYS_TRACE="$TRACE" CRYS_TRACE_CSV="$OUT/scroll.csv" CRYS_TRACE_ROWS="$CRYS_TRACE_ROWS" \
NESRECOMP_NO_LAUNCHER=$( [ "$LAUNCHER" = "1" ] && echo 0 || echo 1 ) \
  "$GAME" "${ARGS[@]}" > "$OUT/trace.log" 2>&1
RC=$?
set -e

# Collect the anchor. `wait` reports the helper's exit status, which is 0/1/2/3
# and each means something different (see state_anchor.py) -- so it is captured,
# not tested for truthiness: 3 is a state that exists and was never verified,
# which is not the same as no state, and collapsing the two is how a capture
# ends up quoting a replay that cannot be trusted.
ANCHOR_RC=0
A_FRAME=""; P_FRAME=""; P_MEM=""; STATE_BYTES=""; P_GAP=""
if [ -n "$ANCHOR_PID" ]; then
    if wait "$ANCHOR_PID"; then ANCHOR_RC=0; else ANCHOR_RC=$?; fi
    trap - EXIT
    ANCHOR_PID=""
    if [ -s "$OUT/anchor.json" ]; then
        # anchor.json is written by our own tool, and python3 is already a
        # dependency of everything here, so read it properly rather than
        # grepping for a number out of a JSON document.
        while IFS='=' read -r k v; do
            case "$k" in
                anchor_frame)   A_FRAME="$v" ;;
                probe_frame)    P_FRAME="$v" ;;
                probe_mem_frame) P_MEM="$v" ;;
                probe_gap)      P_GAP="$v" ;;
                state_bytes)    STATE_BYTES="$v" ;;
            esac
        done <<EOF
$(venv/bin/python3 - "$OUT/anchor.json" <<'PY'
import json, sys
try:
    rec = json.load(open(sys.argv[1]))
except Exception as e:
    print(f"anchor.json unreadable: {e}", file=sys.stderr)
    sys.exit(0)
for k in ("anchor_frame", "probe_frame", "probe_mem_frame", "probe_gap", "state_bytes"):
    if rec.get(k) is not None:
        print(f"{k}={rec[k]}")
PY
)
EOF
    fi
    if [ ! -s "$OUT/state.bin" ]; then
        A_FRAME=""; P_FRAME=""; P_MEM=""
    fi
fi
ANCHOR_OK=0
[ -n "$A_FRAME" ] && ANCHOR_OK=1

# Collect the load helper (load-only captures; the combined job's result is
# already in ANCHOR_RC via anchor.log). A failed load means this capture ran
# from power-on, not from CRYS_LOAD_STATE -- say so where it will be seen.
if [ -n "$LOAD_PID" ]; then
    if wait "$LOAD_PID"; then LOAD_RC=0; else LOAD_RC=$?; fi
    LOAD_PID=""
    grep -E "^state_load:" "$OUT/load.log" || true
    if [ "$LOAD_RC" != "0" ]; then
        echo "play_record: WARNING: the state load FAILED (rc=$LOAD_RC, see $OUT/load.log);" >&2
        echo "             this capture ran from power-on, NOT from $LOAD_STATE." >&2
    fi
fi

if [ ! -s "$OUT/repro.input" ]; then
    echo
    echo "play_record: no vector written -- see $OUT/trace.log" >&2
    # The likeliest cause when extras are in play, because a flag the binary
    # does not know is "unknown argument" and exit 2, and nothing else in the
    # summary would point at it.
    if [ -n "$EXTRA" ]; then
        echo "             CRYS_EXTRA was: $EXTRA" >&2
        echo "             A flag nes_game does not recognise stops it before any" >&2
        echo "             frame runs, and this is what that looks like. Check" >&2
        echo "             trace.log for 'unknown argument'." >&2
    fi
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

# With CRYS_LOAD_STATE the recorder stamped session-relative frames (its
# own counter from 0), but a replay starts from the loaded state's engine
# counter. Shift every stamp by LOAD_FRAME so --load-state + --input
# reproduces the capture, and REC_TOTAL is the --frames total the replay
# needs (the engine counter at the end of the recording).
REC_TOTAL=$REC_FRAMES
if [ -n "$LOAD_STATE" ]; then
    awk -v off="$LOAD_FRAME" 'BEGIN { OFS = " " } /^[0-9]+ / { $1 += off } { print }' \
        "$OUT/repro.input" > "$OUT/repro.shifted" &&
        mv "$OUT/repro.shifted" "$OUT/repro.input"
    REC_TOTAL=$((LOAD_FRAME + REC_FRAMES))
fi

cat >> "$OUT/repro.input" <<EOF
#
# --- replay (what this capture was) ---
#
#   cd "$PWD" && CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
#       $LOAD_STATE_ARG --frames $REC_TOTAL --input $OUT/repro.input --ram-init zeros $MODS_ARG$EXTRA_CONT \\
#       --present-out $OUT/r_ --present-every 1
#
# $MODS_ARG is the catalog snapshot above, and it is REQUIRED, not tidiness: the
# window read build-cycle/mods and the headless host reads nothing without
# --mods-root, so leaving it off replays the capture with a different set of
# mods -- measured as a 122952-byte difference in the save state, which the
# anchor gate reads as a permanent mismatch.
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

if [ "$ANCHOR_OK" = "1" ]; then
if [ -n "$P_MEM" ]; then
cat >> "$OUT/repro.input" <<EOF
#
# --- replay FROM THE ANCHOR (the reproducible one) ---
#   anchor frame $A_FRAME   probe frame $P_FRAME, $P_GAP frames later
#
#   cd "$PWD" && CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
#       --load-state $OUT/state.bin --frames $REC_TOTAL \\
#       --input $OUT/repro.input --ram-init zeros $MODS_ARG$EXTRA_CONT \\
#       --save-state $P_MEM:$OUT/replay.bin
#
#   venv/bin/python3 tools/state/state_check.py $OUT
#
# --mods-root $OUT/mods is REQUIRED here and is not optional tidiness: the window
# reads build-cycle/mods and cannot be pointed elsewhere, the headless host reads
# NO catalog without it, and the windowed state carries a 122952-byte `MOD `
# chunk the bare replay has no source for. Omit it and state_check.py reports
# DIFFERENT SIZE on every capture, which reads as a broken anchor and is not.
#
# --save-state is $P_MEM: the window probe frame $P_FRAME MINUS ONE. The window's
# TCP counter counts frames COMPLETED, while --save-state M saves after frame M
# has RAN. anchor.json records that conversion so it happens once, in one place.
#
# What the comparison will and will not say. The engine half is verified on this
# ROM: a state carries the machine, and --load-state plus N frames is
# byte-identical to never stopping. Whether a WINDOWED capture and a headless
# replay from its anchor agree, and for how many frames, is NOT measured here --
# AGENTS.md's windowed/headless divergence was measured on the sibling project
# and must be re-derived. So treat a MATCHES as the first real answer this cart
# has given and a DRIFTED as one measurement of one run, not as a fixed horizon.
#
# --frames is still the TOTAL ($REC_TOTAL), not the frames after the anchor: the
# save state carries the host's frame counter and --load-state continues from it
# (cyc_host.c: s_loaded_frame = cyc_ring_frame at save time).
#
# What the anchor does NOT buy: a state cannot undo a divergence that already
# happened, so everything before frame $A_FRAME is still a different run. And our
# own mods put nothing in the save state -- CycHostExtras has no savestate hook
# and src/crys_host_extras.c registers none -- so a mod's own records arrive
# empty and rebuild over the first frame or two.
EOF
else
cat >> "$OUT/repro.input" <<EOF
#
# --- replay FROM THE ANCHOR ---
#   anchor frame $A_FRAME (CRYS_ANCHOR_PROBE was 0, so there is no probe state
#   and nothing to check the replay against -- see tools/state/README.md)
#
#   cd "$PWD" && CRYS_TRACE=1 ./build-cycle/nes_game "roms/Crystalis (USA, Europe).nes" \\
#       --load-state $OUT/state.bin --frames $REC_TOTAL \\
#       --input $OUT/repro.input --ram-init zeros $MODS_ARG$EXTRA_CONT
#
# --frames is still the TOTAL ($REC_TOTAL), not the frames after the anchor: the
# save state carries the host's frame counter and --load-state continues from it.
# A state cannot undo a divergence that already happened, so everything before
# frame $A_FRAME is still a different run.
EOF
fi
fi

echo
echo "=== recorded $REC_FRAMES frames, $REC_STEPS input steps (exit $RC) ==="
grep -E "^crys:" "$OUT/trace.log" || true
echo
echo "Replay it with:"
echo "  CRYS_TRACE=1 ./build-cycle/nes_game \"$ROM\" \\"
echo "      $LOAD_STATE_ARG --frames $REC_TOTAL --input $OUT/repro.input --ram-init zeros $MODS_ARG$EXTRA_CONT \\"
echo "      --present-out $OUT/r_ --present-every 1 2> $OUT/replay.log"

if [ "$ANCHOR_OK" = "1" ]; then
    echo
    echo "Anchor: frame $A_FRAME, $STATE_BYTES bytes -> $OUT/state.bin"
    echo "  From frame $A_FRAME on, a replay that loads it starts from EXACTLY"
    echo "  this run's machine -- the dungeon/loot RNG included. Reproduce it with:"
    echo
    echo "  CRYS_TRACE=1 ./build-cycle/nes_game \"$ROM\" \\"
    echo "      --load-state $OUT/state.bin --frames $REC_TOTAL \\"
    echo "      --input $OUT/repro.input --ram-init zeros $MODS_ARG$EXTRA_CONT \\"
    if [ -n "$P_MEM" ]; then
        echo "      --save-state $P_MEM:$OUT/replay.bin \\"
    fi
    echo "      --present-out $OUT/r_ --present-every 1"
    echo
    echo "  --frames is still the TOTAL ($REC_TOTAL), not the frames after the anchor:"
    echo "  the save state carries the host's frame counter and --load-state continues"
    echo "  from it (cyc_host.c: s_loaded_frame = cyc_ring_frame at save)."
    if [ -n "$P_MEM" ]; then
        echo
        echo "  That command also writes the replay's own state to $OUT/replay.bin."
        echo "  This capture holds the WINDOW's state for that same frame (frame"
        echo "  $P_FRAME, $P_GAP frames past the anchor), so the two can be compared:"
        echo
        echo "    venv/bin/python3 tools/state/state_check.py $OUT"
        echo
        echo "  ($P_MEM is the window probe frame $P_FRAME minus one: the window counts"
        echo "   frames COMPLETED, the headless host saves after a frame RAN."
        echo "   state_check.py reads that out of anchor.json rather than repeating it.)"
        echo
        echo "  This is the FIRST such comparison on this cart, so its verdict is a"
        echo "  measurement rather than a known horizon: whether a windowed capture and"
        echo "  a headless replay from its anchor hold together, and for how long, has"
        echo "  NOT been measured here. Read a DRIFTED as one run's number, and read"
        echo "  tools/state/README.md before quoting either one."
    fi
elif [ "$ANCHOR" != "0" ]; then
    echo
    echo "Anchor: NONE (helper exit $ANCHOR_RC) -- see $OUT/anchor.log"
    case "$ANCHOR_RC" in
        1) cat <<'EOT'
  The debug port never opened. If CRYS_TCP named a port something else was
  holding it, or the run died before the server came up.
EOT
            ;;
        2) cat <<EOT
  The window ended before frame $ANCHOR, so nothing was saved. The capture
  itself is fine -- vector, trace and shots are all present and usable -- but it
  replays from power-on, which is the run that may already have parted company
  with the window. Lower CRYS_ANCHOR toward the start, or run the session longer.
EOT
            ;;
        3) cat <<EOT
  The state WAS saved but the run ended before the +$ANCHOR_PROBE-frame probe,
  so there is nothing to check a replay against. The state is usable; it is just
  unverified. Re-capture with the probe frame inside the run.
EOT
            ;;
        *) echo "  The helper exited $ANCHOR_RC, which it should not. That is a bug" \
                  " in tools/state/state_anchor.py; $OUT/anchor.log has its last words." ;;
    esac
    echo "  CRYS_ANCHOR=0 stops asking for one."
fi