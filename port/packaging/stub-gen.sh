#!/bin/sh
# Stands in for generated/port-gen, so the port's own parts can be configured and built without a game
# (the game's code is translated and compiled on the player's machine).  stub-gen.sh DIR
set -e
mkdir -p "${1:?usage: stub-gen.sh DIR}"
: > "$1/funcs.h"
echo '#include "funcs.h"' > "$1/code_000.c"
: > "$1/table.c"
: > "$1/imports.c"
