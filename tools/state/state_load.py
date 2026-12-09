#!/usr/bin/env python3
"""Load a save state into the RUNNING window over its TCP debug server.

The windowed host has no --load-state CLI path (the flag forces headless
at parse time); the in-window load is the F9 slot key or this TCP command
(cyc_sdl.c: tcp_load_state). play_record.sh uses this for CRYS_LOAD_STATE
captures: connect as soon as the port opens, load, disconnect at once so
the single client slot is free for the anchor helper or a RAM tap.

    venv/bin/python3 tools/state/state_load.py --port 9091 \
        --path "build-cycle/saves/Crystalis (USA, Europe).cycstate"

Exits 0 only if the load response came back ok; prints the engine frame
the host continued from. The path is made absolute (the host resolves it
against its own working directory, which is the repo root under
play_record.sh, but absolute is unambiguous either way).
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from state_anchor import Client, wait_for_port


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, required=True)
    ap.add_argument("--path", required=True, help="save state file to load")
    ap.add_argument("--timeout", type=float, default=60.0,
                    help="seconds to wait for the debug port (default 60)")
    args = ap.parse_args()

    path = os.path.abspath(args.path)
    client = wait_for_port(args.port, time.time() + args.timeout)
    if client is None:
        print(f"state_load: no debug server on port {args.port} within "
              f"{args.timeout:.0f}s")
        return 1
    try:
        r = client.call("load_state", path=path)
        print(f"state_load: loaded {path} -> frame {r.get('frame')}")
        return 0
    except Exception as e:  # noqa: BLE001 - report and exit nonzero
        print(f"state_load: load_state failed: {e}")
        return 1
    finally:
        client.close()


if __name__ == "__main__":
    sys.exit(main())
