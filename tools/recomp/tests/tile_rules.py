"""The scenario's rules that a tile's methods look up, for the overrides
suite (gen_overrides.py; civ3/game/tile_methods.cpp, docs/re/map.md, "The
vtable"). gen_overrides registers the kinds among its combined ones:

- rule-jobs: the scenario's worker jobs (a global, scenario_worker_jobs),
  JOBS of random bytes but for their techs, each none (-1), one of the
  scenario's TECHS or now and then its count (which the check of a tech
  takes for one no one has); the scenario's tech count, and the game's
  mask of the players who know each tech (game.h's 0x4f4), random;
- rule-map: the map that the tiles' terrain rules ask for a terrain's TERR
  record (a global, tile_map): random bytes but for its vtable, whose slot
  0x8c (Map::scenario_record) writes the record of the terrain asked for,
  of the map's TERRAINS (rule_terrain_record), and the terrain each worker
  job makes (map.h's 0x54, 0x14 apart), one of the 14 or any (14); each
  record's worker job (0x70) none or one of the JOBS, and its pollution
  effect (0x74) none, a terrain or any.

The terrain type and base terrain that the rules ask the tile for are the
callbacks tile_terrain_index (one of the TERRAINS) and the owners of the
tile's city and building tile_player_index (none or one of the 32
players), gen_overrides' CALLBACKS."""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

# The worker jobs (13 of 0x74, the tech each needs at 0x48), the techs, and
# the game's mask of who knows each.
JOB_SIZE, JOBS, JOB_TECH = 0x74, 13, 0x48
TECHS, GAME_KNOWN = 8, 0x4F4
# The terrains (14 TERR records of 0xf0), their worker job and pollution
# effect, and the map's terrain made by each worker job.
TERRAINS, TERR_SIZE, TERR_JOB, TERR_POLLUTION = 14, 0xF0, 0x70, 0x74
MAP_SIZE, MAP_JOB_TERRAINS, MAP_JOB_STRIDE = 0x200, 0x54, 0x14
# Where the rule-map keeps the address of its TERR records, past the map's
# fields that the rules read, which rule_terrain_record reads.
MAP_RECORDS = 0x1FC
ANY = 14
TERR_TAG = int.from_bytes(b"TERR", "little")
# The map's record lookup (thiscall: tag, index, out): the TERR record of
# the index, written to out.
RECORD = ("push edx", "mov eax, dword ptr [esp+12]", f"imul eax, eax, {TERR_SIZE:#x}",
          f"add eax, dword ptr [ecx+{MAP_RECORDS:#x}]", "mov edx, dword ptr [esp+16]", "mov dword ptr [edx], eax",
          "pop edx", "ret 12")

KINDS = {"rule-jobs": 1, "rule-map": 1}
FIRST = ()
GUESTS = {"rule-map": (("rule_terrain_record", None),)}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def jobs(rng: random.Random, lay, st, places: dict[str, int]) -> int:
    """The worker jobs (the module's doc): their address."""
    data = Sparse(JOB_SIZE * JOBS)
    for k in range(JOBS):
        r = rng.random()
        tech = -1 if r < 0.3 else TECHS if r < 0.35 else rng.randrange(TECHS)
        data.pack_into("<i", JOB_SIZE * k + JOB_TECH, tech)
    w32(st, places["scenario_tech_count"], TECHS)
    w32(st, places["game"] + GAME_KNOWN, place(lay, st, bytes(rng.getrandbits(8) for _ in range(4 * TECHS))))
    return place(lay, st, data)


def rule_map(rng: random.Random, lay, st, guests) -> int:
    """The map of the terrains' records (the module's doc): its address."""
    records = Sparse(TERR_SIZE * TERRAINS)
    for k in range(TERRAINS):
        job = -1 if rng.random() < 0.4 else rng.randrange(JOBS)
        r = rng.random()
        pollution = -1 if r < 0.4 else ANY if r < 0.55 else rng.randrange(TERRAINS)
        records.pack_into("<ii", TERR_SIZE * k + TERR_JOB, job, pollution)
    vtable = lay.place(0x90, 0)
    w32(st, vtable + 0x8C, guests["rule_terrain_record"].entry)
    data = Sparse(MAP_SIZE)
    data.pack_into("<I", 0, vtable)
    for j in range(JOBS):
        data.pack_into("<i", MAP_JOB_TERRAINS + MAP_JOB_STRIDE * j, ANY if rng.random() < 0.2 else
                       rng.randrange(TERRAINS))
    data.pack_into("<I", MAP_RECORDS, place(lay, st, records))
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS."""
    if base == "rule-jobs":
        return jobs(rng, lay, st, places)
    return rule_map(rng, lay, st, guests)
