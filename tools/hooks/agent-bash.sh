#!/usr/bin/env bash
# The agents' PreToolUse hook of their shell tool (.claude/settings.json,
# .codex/hooks.json): refuses a command line that would get past the git hooks
# of tools/hooks (AGENTS.md, "Testing"): git commit with --no-verify or -n,
# git push or git merge with --no-verify, and what sets or unsets
# core.hooksPath (git -c, --config-env, git config, GIT_CONFIG_* variables).
# Reading core.hooksPath and tools/hooks/install.sh pass.
#
# The hook's input is on stdin, the command line at tool_input.command. It
# exits 2 with the reason on stderr to refuse, and 0 with no output to let the
# command run. The words are read as the shell would split them
# (agent-bash.awk): quotes, escapes, comments, here-documents (whose text is no
# command), the commands of a list or pipeline, $( ) and ` `, env-like
# wrappers and sh -c's script. What it doesn't see: aliases, scripts that run
# git, and a command made at run time; a false refusal of an ordinary command
# would be worse than those. Where the check itself fails it refuses nothing
# (exit 1, which the harnesses show but don't take for a refusal), as exit 2
# would stop every command.
#
# It needs nothing built, only bash and a POSIX awk.
set -uo pipefail

if ! reason=$(awk -f "$(dirname "$0")/agent-bash.awk"); then
	echo "agent-bash.sh: the check failed; nothing was refused" >&2
	exit 1
fi
[[ -z $reason ]] && exit 0
echo "Refused: $reason. The git hooks of tools/hooks are not bypassed (AGENTS.md, \"Testing\"): fix what they refuse instead." >&2
exit 2
