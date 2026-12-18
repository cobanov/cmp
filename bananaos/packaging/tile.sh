#!/bin/bash
set -eu
exec "$(dirname "$0")/../apps/cmp/launch.sh" "$@"
