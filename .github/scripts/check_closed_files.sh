#!/usr/bin/env bash
# Closed-hardware guard for the Ariadne Lite fork.
#
# Fails when boards/th3seus/ contains a schematic, PCB layout or a file
# whose name contains "schematic". Those files live in a private
# repository and must never be published here (design D5).
#
# Usage: check_closed_files.sh [repo-root]   (default: current directory)
set -euo pipefail

root="${1:-.}"
dir="${root%/}/boards/th3seus"

if [ ! -d "$dir" ]; then
	echo "closed-files guard: $dir not found" >&2
	exit 1
fi

found="$(find "$dir" -type f \( \
	-iname '*.pdf' -o \
	-iname '*.schdoc' -o \
	-iname '*.pcbdoc' -o \
	-iname '*.kicad_*' -o \
	-iname '*.brd' -o \
	-iname '*.sch' -o \
	-iname '*schematic*' \
	\) -print | sort)"

if [ -n "$found" ]; then
	echo "::error::closed hardware files found under boards/th3seus/ (they belong in the private hardware repository):"
	echo "$found" | sed 's/^/  /'
	exit 1
fi

echo "closed-files guard: OK, no schematic, layout or PDF files under boards/th3seus/"
