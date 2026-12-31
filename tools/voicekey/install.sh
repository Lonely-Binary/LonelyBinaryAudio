#!/bin/sh
# Installs voicekey-status and adds the status-light hooks for the coding agents found on this computer.
#   sh install.sh            install
#   sh install.sh --remove   take the hooks out again
# Changed settings files are first copied to <name>.before-voicekey. Needs python3.
set -e
here=$(cd "$(dirname "$0")" && pwd)
bin="$HOME/.local/bin"
mkdir -p "$bin"
cp "$here/voicekey-status" "$bin/voicekey-status"
chmod +x "$bin/voicekey-status"
python3 "$here/hooks.py" "$bin/voicekey-status" "$@"
