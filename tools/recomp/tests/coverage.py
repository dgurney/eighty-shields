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


# The share of an original's blocks that its function's states must reach.
FLOOR = 0.8

# Whether a function under the floor fails the run (--coverage-floor makes
# it fail regardless), off until the generators under it are fixed.
FAILS = False

_LOCALE = ("the C locale: __lc_handle[LC_CTYPE] is 0 in the image and nothing writes it (setlocale is not linked, "
           "docs/re/crt.md, \"The locale\"), so the other locale's path never runs")
_SMALL_BLOCKS = ("the runtime picks its heap at run time (__heap_select), and on the platform's Windows version it "
                 "picks the process heap: the small-block heaps' paths (__active_heap 2 and 3) never run "
                 "(docs/re/crt.md, \"The heap it chooses\")")
_INLINED_LIST = ("the build inlines the list's seek and item accessors, whose checks for a negative index, a null "
                 "node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle "
                 "and its index stays in [0, count))")

# The functions that no state can take to the floor, by name (overrides.toml):
# the paths they miss are ones no game takes, each with its reason.
_RACE_RESIZE = ("its only caller is the scenario's reset (0x00594160), which resizes every section to 0; RACE's reader inlines its own resize (docs/re/bic.md, Sections), so the new array's "
                "allocation and construction never run")
_RACE_LISTS = ("its only callers (0x00596362 and 0x0059b50d, and the same two for each list) pass a count of 0 and borrowed 1, the clean-up of a local RACE record and of the "
               "records' constructor; the readers set the lists inline, so the allocation for a count never runs")


EXCEPTIONS: dict[str, str] = {
    "unit_type_has_ability": ("every caller asks for an ability below 31: the constants of its 150-odd calls and of "
                              "the unit's has_ability (0x005bc8b0), which passes its own on, and the general tile "
                              "search's filter, its object's +0x18 (0x00a46958), which only the object's static "
                              "initialiser sets, to 0 (0x0052bdd1); more_abilities, which abilities from 32 read, "
                              "is 0 in every scenario too (docs/re/bic.md, PRTO)"),
    "scenario_resize_civilizations": (_RACE_RESIZE),
    "biq_civilization_set_city_names": (_RACE_LISTS),
    "biq_civilization_set_military_leaders": (_RACE_LISTS),
    "biq_civilization_set_scientific_leaders": (_RACE_LISTS),
    "toupper": (_LOCALE),
    "tolower": (_LOCALE),
    "_strupr": (_LOCALE),
    "_stricmp": (_LOCALE),
    "_strnicmp": (_LOCALE),
    "isdigit": ("__mb_cur_max is 1 in the image and nothing writes it, so the _isctype call for a "
                          "multibyte locale never runs"),
    "isspace": ("__mb_cur_max is 1 in the image and nothing writes it, so the _isctype call for a "
                          "multibyte locale never runs"),
    "_set_osfhnd": ("its mirroring of handles 0 to 2 to SetStdHandle is a console program's only (__app_type "
                          "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")"),
    "_free_osfhnd": ("its clearing of handles 0 to 2 with SetStdHandle is a console program's only (__app_type "
                           "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")"),
    "civilopedia_read": ("its entries' allocations failing (the e == 0 branch of each, which adds a null entry): "
                               "its later passes call methods of every entry, which a null one crashes, so the "
                               "states hold their allocations, as the game's do but out of memory"),
    "sprintf": ("the string's count starts at 0x7FFFFFFF: _flsbuf runs only after 2 GiB of output"),
    "realloc": _SMALL_BLOCKS + ("; and the size-0 blocks before HeapAlloc and HeapReAlloc are dead, as realloc "
                                "frees and returns at a size of 0 on entry"),
    "free": _SMALL_BLOCKS,
    "_msize": _SMALL_BLOCKS,
    "calloc": _SMALL_BLOCKS,
    "_heap_init": _SMALL_BLOCKS,
    "name_list_sort": _INLINED_LIST,
    "list_box_find": _INLINED_LIST + ("; a negative saved index is restored only if the cursor's index was negative, "
                                      "which the constructor and the seeks never leave"),
    "biq_civilization_base_construct": (
        "the inlined setters free the three name lists only if they are set, and the constructor has just cleared "
        "them"),
    "player_base_construct": (
        "the loops that free the nodes of the lists at +0x1cd0 and +0x1ed0 run on lists the constructor has just "
        "made empty"),
    "scenario_record_write": ("dataio_write fails only on an empty block, and set_block has just set a "
                                        "fixed block"),
    "int_list_reset": ("an inlined erase copies the empty range [end, end): its copy loop never runs"),
    "terrain_construct": ("the inlined array reset frees its buffer only if it is set, and the "
                                    "constructor has just cleared it"),
    "noise_map_at": ("the clamps of the interpolated value below 0 and above 255: the bilinear weights "
                               "of a map's tile keep it in 0..255"),
    "map_make_regions": ("joining a neighbour's region needs a landmass with 0xffff regions or more, which no map "
                         "holds (the function counts only regions with tiles)"),
    "campaign_record_reload": "the truncation to 10 entries runs on a vector that has just been emptied",
    "replay_construct": ("the null result of operator new, after which the original writes through it (a state the "
                         "original does not run to its end)"),
}


def exceptions() -> dict[str, str]:
    """EXCEPTIONS' reasons, by function."""
    return dict(EXCEPTIONS)
