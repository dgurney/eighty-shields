#!/usr/bin/env bash
# Enables the repository's git settings in its shared configuration, so that
# every worktree has them: the hooks of tools/hooks (core.hooksPath, which git
# takes relative to each worktree's own root, so each runs its own checkout's
# hooks). CMake's configure runs it in a git checkout. A setting that holds
# another value is left as it is, said on stderr: someone set it on purpose.
set -euo pipefail
cd "$(dirname "$0")/../.."

# One setting a line: its name, then its value.
settings=(
	"core.hooksPath tools/hooks"
)

for setting in "${settings[@]}"; do
	name=${setting%% *} value=${setting#* }
	current=$(git config --local --get "$name" || true)
	if [[ -z $current ]]; then
		git config --local "$name" "$value"
	elif [[ $current != "$value" ]]; then
		echo "tools/hooks/install.sh: $name is $current here, not $value; left as it is" >&2
	fi
done
