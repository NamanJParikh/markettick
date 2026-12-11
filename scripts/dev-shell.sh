#!/usr/bin/env bash
# Open a shell in the Linux dev container with the repo mounted at /src.
#   scripts/dev-shell.sh                         # interactive shell
#   scripts/dev-shell.sh cmake --preset debug    # run one command
#
# Presets write to build/<preset> on both macOS and Linux: delete it when switching between them.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
image="markettick-dev"

docker build -q -t "$image" "$repo_root/docker" >/dev/null

# --security-opt seccomp=unconfined: lets ThreadSanitizer and gdb control address-space layout.
tty_flag=""
if [ -t 0 ]; then tty_flag="-it"; fi
exec docker run --rm $tty_flag \
    --security-opt seccomp=unconfined \
    -v "$repo_root":/src -w /src \
    "$image" "${@:-bash}"
