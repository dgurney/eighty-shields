#!/usr/bin/env bash
# The key of the gate's receipts (AGENTS.md, "Checkpoints"; docs/testing.md,
# "Receipts"): the git tree of a checkout's content with the paths that are no
# input of the gate removed. The same content gives the same key as a commit,
# as a checkout with it uncommitted, and as a copy without git (a `git archive`
# copy, Boat's source snapshot), so a run of any of them counts for the others.
#
#   inputs-tree.sh <commit>          the key of a commit's tree
#   inputs-tree.sh --worktree [dir]  the key of what is on disk in dir (default
#                                    the current directory): tracked and
#                                    untracked files that aren't ignored
#
# A checkout's index and objects are left alone: the files go into a
# temporary index, and new objects into a temporary directory. A directory
# without .git of its own is read through an empty temporary repository, with
# only its own .gitignore files and none of the user's git configuration, as a
# copy holds exactly what a commit or `git ls-files --exclude-standard` gave
# it. That agrees with a checkout only because no tracked file matches
# .gitignore (tools/hooks/pre-commit keeps it so).
#
# It needs nothing built, only bash and git.
set -euo pipefail

# The paths that are no input: what no build step and no test of the gate
# reads. Only Markdown: nothing of the build, the tester, the scripts or
# their tests opens a .md file (they name docs in messages only), and
# json_ban, which reads every file, finds nothing in one by its extension.
# Not the rest of docs/, which json_ban reads. A path wrongly left out here
# lets an untested change through; one wrongly kept only costs a rerun.
not_inputs=(':(top,glob)**/*.md')

usage() {
	echo "usage: inputs-tree.sh <commit> | --worktree [dir]" >&2
	exit 2
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/inputs-tree.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
# A hook's git sets some of these: the files and objects here are this script's.
unset GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES
export GIT_INDEX_FILE=$tmp/index

# Keeps new objects out of the checkout's store, which is still read.
own_objects() {
	local objects
	objects=$(cd "$(git rev-parse --git-path objects)" && pwd)
	mkdir "$tmp/objects"
	export GIT_OBJECT_DIRECTORY=$tmp/objects GIT_ALTERNATE_OBJECT_DIRECTORIES=$objects
}

case ${1:-} in
--worktree)
	(($# <= 2)) || usage
	dir=$(cd "${2:-.}" && pwd)
	# The directory decides which repository, if any, not the caller's.
	unset GIT_DIR GIT_WORK_TREE GIT_COMMON_DIR
	cd "$dir"
	# Its own .git only: a copy inside a checkout is no part of it.
	if [[ -e .git ]]; then
		own_objects
		# Tracked files that are ignored stay, as they would in a commit.
		if git rev-parse -q --verify 'HEAD^{tree}' >/dev/null; then
			git read-tree HEAD
		fi
	else
		export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null
		git init -q --template= "$tmp/repo"
		export GIT_DIR=$tmp/repo/.git GIT_WORK_TREE=$dir
		git config core.excludesFile /dev/null
	fi
	git add -A
	;;
-* | "") usage ;;
*)
	(($# == 1)) || usage
	commit=$(git rev-parse -q --verify "$1^{commit}") || {
		echo "inputs-tree.sh: $1 is no commit" >&2
		exit 2
	}
	own_objects
	git read-tree "$commit"
	;;
esac
# A commit being pushed can have older Markdown than the checkout. Drop the
# excluded files from the temporary index regardless of either version.
git rm -r -q -f --cached --ignore-unmatch -- "${not_inputs[@]}"
git write-tree
