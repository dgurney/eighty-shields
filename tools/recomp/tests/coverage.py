"""The coverage floor of the overrides suite (README.md, "Coverage of the
originals"): each hand-written function's tests must reach at least FLOOR
of its original's blocks under Unicorn (report.function_coverage), or the
function fails, unless EXCEPTIONS lists it with the reason it cannot.

A function under the floor has states that miss its original's paths: a
generator that returns early, crashes or never makes the case that a path
reads, which its tests then pass without checking. The fix is the
generator's, not the list's: the list is for paths that no state of the
tester can reach (a path the game reaches only in a session the golden
master covers, an error path that no state can make), each with its
reason."""

from dataclasses import dataclass

# The share of an original's blocks that its function's states must reach.
FLOOR = 0.8

# Whether a function under the floor fails the run (--coverage-floor makes
# it fail regardless), off until the generators under it are fixed.
FAILS = False

RELEASES = ("steam", "gog")


@dataclass(frozen=True)
class Listed:
    reason: str
    releases: tuple[str, ...] = RELEASES


_LOCALE = ("the C locale: __lc_handle[LC_CTYPE] is 0 in the image and nothing writes it (setlocale is not linked, "
           "docs/re/crt.md, \"The locale\"), so the other locale's path never runs")
_SMALL_BLOCKS = ("GOG's runtime picks its heap at run time (__heap_select), and on the platform's Windows version it "
                 "picks the process heap: the small-block heaps' paths (__active_heap 2 and 3) never run "
                 "(docs/re/crt.md, \"The heap GOG chooses\")")
_INLINED_LIST = ("GOG's build inlines the list's seek and item accessors, whose checks for a negative index, a null "
                 "node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle "
                 "and its index stays in [0, count)); Steam's calls them out of line")

# The functions that no state can take to the floor, by name (overrides.toml):
# the paths they miss are ones no game takes, each with its reason, on the
# releases where it holds.
EXCEPTIONS: dict[str, Listed] = {
    "toupper": Listed(_LOCALE),
    "tolower": Listed(_LOCALE),
    "_strupr": Listed(_LOCALE),
    "_stricmp": Listed(_LOCALE),
    "_strnicmp": Listed(_LOCALE),
    "isdigit": Listed("__mb_cur_max is 1 in the image and nothing writes it, so the _isctype call for a "
                          "multibyte locale never runs"),
    "isspace": Listed("__mb_cur_max is 1 in the image and nothing writes it, so the _isctype call for a "
                          "multibyte locale never runs"),
    "sprintf": Listed("the string's count starts at 0x7FFFFFFF: _flsbuf runs only after 2 GiB of output"),
    "realloc": Listed(_SMALL_BLOCKS + "; and the size-0 blocks before HeapAlloc and HeapReAlloc are dead, as "
                          "realloc frees and returns at a size of 0 on entry", ("gog",)),
    "free": Listed(_SMALL_BLOCKS, ("gog",)),
    "_msize": Listed(_SMALL_BLOCKS, ("gog",)),
    "calloc": Listed(_SMALL_BLOCKS, ("gog",)),
    "_heap_init": Listed(_SMALL_BLOCKS, ("gog",)),
    "name_list_sort": Listed(_INLINED_LIST, ("gog",)),
    "list_box_find": Listed(_INLINED_LIST + "; a negative saved index is restored only if the cursor's index "
                                "was negative, which the constructor and the seeks never leave", ("gog",)),
    "biq_civilization_base_construct": Listed(
        "the inlined setters free the three name lists only if they are set, and the constructor has just cleared "
        "them"),
    "player_base_construct": Listed(
        "the loops that free the nodes of the lists at +0x1cd0 and +0x1ed0 run on lists the constructor has just "
        "made empty"),
    "scenario_record_write": Listed("dataio_write fails only on an empty block, and set_block has just set a "
                                        "fixed block"),
    "int_list_reset": Listed("an inlined erase copies the empty range [end, end): its copy loop never runs"),
    "terrain_construct": Listed("the inlined array reset frees its buffer only if it is set, and the "
                                    "constructor has just cleared it"),
    "noise_map_at": Listed("the clamps of the interpolated value below 0 and above 255: the bilinear weights "
                               "of a map's tile keep it in 0..255"),
    "map_make_regions": Listed("joining a neighbour's region needs a landmass with 0xffff regions or more, "
                                   "which no map holds (the function counts only regions with tiles); Steam's "
                                   "build also tests a local's address for null"),
    "biq_game_setup_reset": Listed("the start year is clamp(-4000, -10000, 10000) of constants, never 0",
                                       ("steam",)),
    "flc_open": Listed("Steam's build frees an old mapping and palette that close has just cleared, tests a "
                           "mode with neither bit that no caller passes, and checks results of allocations "
                           "after which the original writes through null", ("steam",)),
    "city_form_refresh": Listed("Steam's build tests the address of a local for null", ("steam",)),
    "campaign_record_reload": Listed("the truncation to 10 entries runs on a vector that has just been "
                                         "emptied", ("gog",)),
    "replay_construct": Listed("the null result of operator new, after which the original writes through it "
                                   "(a state the original does not run to its end)", ("gog",)),
}


def exceptions(release: str) -> dict[str, str]:
    """The release's EXCEPTIONS, as their reasons."""
    return {n: e.reason for n, e in EXCEPTIONS.items() if release in e.releases}
