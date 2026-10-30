"""What every state of the overrides suite must keep of the game's own
invariants, checked as each state is made (gen_overrides.make_args): a
state that breaks one is one that no game makes, which the original runs
into the ground or past what the test meant to check (README.md,
"Reachable states"). A violation is an error in the generator that made
it, raised with what it broke, rather than a trapped or wild state found
later in the driver.

The checks read the state's own writes. A byte the state does not write is
the driver's fill, which a check takes as unknown: it holds only what the
generators set. Invariants of one world's objects stay with the world
that makes them, which knows them for what they are (a unit's army chain
ends: unit_queries.make_world); these hold for every state.
"""

from __future__ import annotations

import struct

GAME_HUMAN_PLAYERS, GAME_PLAYER_BITS = 0x64, 0x68
PLAYER_SIZE, PLAYER_ID = 0x20E4, 0x1C


class InvalidState(ValueError):
    pass


class Memory:
    """The bytes a state writes, the last write of each."""

    def __init__(self, writes: list[tuple[int, bytes]]):
        self.bytes: dict[int, int] = {}
        for a, data in writes:
            for k, b in enumerate(data):
                self.bytes[a + k] = b

    def read32(self, a: int) -> int | None:
        """The dword at `a`, or None where the state leaves a byte of it to
        the fill."""
        try:
            return struct.unpack("<I", bytes(self.bytes[a + k] for k in range(4)))[0]
        except KeyError:
            return None


def players(mem: Memory, places: dict[str, int]):
    """A player in the game (its bit in the game's) has its index as its
    id, by which the code tests its bit; a player played by a person is in
    the game."""
    bits = mem.read32(places["game"] + GAME_PLAYER_BITS)
    if bits is None:
        return
    for k in range(32):
        if bits >> k & 1 and mem.read32(places["players"] + PLAYER_SIZE * k + PLAYER_ID) not in (k, None):
            raise InvalidState(f"player {k} is in the game, but its id is not {k}")
    humans = mem.read32(places["game"] + GAME_HUMAN_PLAYERS)
    if humans is not None and humans & ~bits:
        raise InvalidState(f"players {humans & ~bits:#x} are played by people, but not in the game ({bits:#x})")


PLAYER_GOLD_KEY = 0x44


def treasuries(mem: Memory, places: dict[str, int]):
    """A player's treasury (the sum of its two words, at the players' or at
    their named globals) is never negative."""
    words = {places[g] + o
             for g, o in (("players", PLAYER_GOLD_KEY), ("players_gold_key", 0)) if g in places}
    for first in words:
        for k in range(32):
            key, rest = mem.read32(first + PLAYER_SIZE * k), mem.read32(first + 4 + PLAYER_SIZE * k)
            if key is not None and rest is not None and (key + rest) & 0x80000000:
                raise InvalidState(f"player {k}'s treasury is negative ({(key + rest) & 0xFFFFFFFF:#x})")


CHECKS = ((("game", "players"), players), (("players",), treasuries), (("players_gold_key",), treasuries))


def settle(st, places: dict[str, int] | None):
    """Makes the state keep the invariants that its kinds write the parts of
    apart, in whatever order they come: the players played by people, which
    a world or an entry's globals choose, are among those in the game,
    which another world sets up (a choice of all of them is of all in the
    game)."""
    if not places or "game" not in places:
        return
    game = places["game"]
    bits, humans = None, None
    for a, data in st.writes:
        for at in (game + GAME_PLAYER_BITS, game + GAME_HUMAN_PLAYERS):
            if a <= at and at + 4 <= a + len(data):
                v = struct.unpack_from("<I", data, at - a)[0]
                if at == game + GAME_PLAYER_BITS:
                    bits = v
                else:
                    humans = v
    if bits is not None and humans is not None and humans & ~bits:
        st.write(game + GAME_HUMAN_PLAYERS, struct.pack("<I", humans & bits))


def check(writes: list[tuple[int, bytes]], places: dict[str, int] | None):
    """Raises InvalidState for the first invariant the state's writes break."""
    if not places:
        return
    mem = None
    for needs, f in CHECKS:
        if all(n in places for n in needs):
            mem = mem or Memory(writes)
            f(mem, places)
