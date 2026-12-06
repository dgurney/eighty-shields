#!/bin/sh
# A rustc wrapper (RUSTC_WRAPPER) that answers cargo's questions of rustc and
# refuses every compile: under it, a cargo build passes only where it has
# nothing to compile (tools/tests/heavy-build.sh). Cargo leaves the wrapper
# out of what decides whether a crate is up to date.
case " $* " in
*" -vV "* | *" --crate-name ___ "*) exec "$@" ;;
*" --crate-name "*) exit 1 ;;
esac
exec "$@"
