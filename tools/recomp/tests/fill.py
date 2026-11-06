"""The fill check has no group exceptions. Exact original-game unset-read
departures can opt in through Known's initial-byte/path/output predicates
(README.md, "Known differences"); every other output stays fill-independent.

Bytes the game itself leaves stale belong to the state, rather than the
fill (gen_overrides.STALE_HEAP, STALE_STACK and STALE_BELOW_PLAYERS). The
empty table keeps the report's count and stale-entry checks available."""

from __future__ import annotations

EXCEPTIONS: dict[str, tuple[int, str]] = {}
