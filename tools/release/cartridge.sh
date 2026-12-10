#!/usr/bin/env bash
# Cartridge identity for the builds and releases.
#
# Crystalis has one cartridge here -- the USA/Europe original -- and every
# release script needs the same facts about it: the ROM path, the
# recompiler config, the SHA-1 the preflight checks, and the name the
# README and the archive print. They live in ONE place (this file) so they
# cannot drift apart: a script that named a different ROM than the others
# would pass its own preflight and recompile the wrong image under this
# project's name. (Adapted from the sister project's two-cartridge version;
# the usa/jp tag survives as the interface, with usa the only entry.)
#
# Source this and call `cartridge_spec usa`, which prints six lines on
# stdout -- ROM path, game config, SHA-1, display name, tag and slug -- all
# RELATIVE to the repository root. Paths may contain spaces, so the caller
# reads them with `mapfile` rather than word-splitting.
cartridge_spec() {
	case "$1" in
		usa)
			printf '%s\n' \
				"roms/Crystalis (USA, Europe).nes" \
				"src/game.toml" \
				"48193a2b2e0a1473d3571a24b881140150dcd877" \
				"Crystalis (USA, Europe)" \
				"usa" \
				"crystalis-recomp"
			;;
		*)
			echo "cartridge_spec: unknown cartridge '$1' (usa)" >&2
			return 2
			;;
	esac
}
