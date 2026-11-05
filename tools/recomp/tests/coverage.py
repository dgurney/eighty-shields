"""The coverage floor of the overrides suite (README.md, "Coverage of the
originals"): each hand-written function's tests must reach at least FLOOR
of its original's blocks under Unicorn (report.function_coverage), or the
function fails, unless EXCEPTIONS lists the blocks that no state can reach,
with the reason: then the rest must reach the floor, and a state that
reaches a listed block fails the entry.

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


@dataclass(frozen=True)
class Unreachable:
    """The original's blocks (their game addresses, as the recompiler splits
    the function) on the paths that `reason` says no game takes."""
    blocks: tuple[int, ...]
    reason: str

_SMALL_BLOCKS = ("the runtime picks its heap at run time (__heap_select), and on the platform's Windows version it "
                 "picks the process heap: the small-block heaps' paths (__active_heap 2 and 3) never run "
                 "(docs/re/crt.md, \"The heap it chooses\")")
_INLINED_LIST = ("the build inlines the list's seek and item accessors, whose checks for a negative index, a null "
                 "node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle "
                 "and its index stays in [0, count))")

# The functions that no state can take to the floor, by name (overrides.toml):
# the paths they miss are ones no game takes, each with its reason.
_RACE_RESIZE = ("its only caller is the scenario's reset (0x00594160), which resizes every section to 0; RACE's "
                "reader inlines its own resize (docs/re/bic.md, Sections), so the new array's allocation and "
                "construction never run")
_RACE_LISTS = ("its only callers, one in each of 0x00596340 and 0x0059b4f0 (city names 0x00596362 and 0x0059b50d, "
               "military leaders 0x0059636f and 0x0059b518, scientific leaders 0x0059637c and 0x0059b523), pass a "
               "count of 0 and borrowed 1, the clean-up of a local RACE record and of the records' constructor; the "
               "readers set the lists inline, so the allocation for a count never runs")


EXCEPTIONS: dict[str, Unreachable] = {
    "unit_score_kill": Unreachable(
        (0x005BF30E, 0x005BF32F, 0x005BF334, 0x005BF337, 0x005BF33E, 0x005BF34C, 0x005BF351,
         0x005BF35D, 0x005BF36B, 0x005BF377, 0x005BF37F, 0x005BF386, 0x005BF3FF, 0x005BF407,
         0x005BF457, 0x005BF463, 0x005BF46F),
        ("the animation queue at 0x005bf30e requires multiplayer at 0x005bf301, inside the "
         "single-player promotion branch entered at 0x005bf10e; the intervening text parameter, "
         "map message, unit-count, tile and preferences queries do not change multiplayer_state, "
         "so this queue insertion runs in no game")),
    "fighter_missile_bombard": Unreachable(
        (0x004A2C42, 0x004A2C4E, 0x004A2C61, 0x004A2C6E, 0x004A2C97, 0x004A2C9C, 0x004A2C9F,
         0x004A2CA6, 0x004A2CB7, 0x004A2CBC, 0x004A2CC4, 0x004A2CD0, 0x004A2CE0, 0x004A2CEA,
         0x004A2CF1, 0x004A2D6A, 0x004A2D6E, 0x004A2DCA, 0x004A2DCE, 0x004A2DDA, 0x004A2DE2,
         0x004A2E40, 0x004A2E51, 0x004A2E62),
        ("the branch at 0x004a2c3a requires fighter_odds (0x004a0ed0, called at 0x004a2be6) to "
         "return 0; every non-trapping return of fighter_odds clamps its result to 1..1023 "
         "(0x004a11c6..0x004a11df), so this duplicate death/animation path runs in no game")),
    "prefs_read_int": Unreachable(
        (0x00585B56, 0x00585B61, 0x00585B6B),
        ("its flag to take the default without asking the file is 0 at all 68 of its call sites: the "
         "paths with it set run in no game")),
    "prefs_read_string": Unreachable(
        (0x00585A39, 0x00585A43, 0x00585A4D),
        ("its flag to take the default without asking the file is 0 at all 20 of its call sites "
         "(0x005501b6 and 0x00592f20 push it after xor eax, eax): the paths with it set run in "
         "no game")),
    "prefs_read_setup": Unreachable(
        (0x00585C1F, 0x00585C2A, 0x00585C34, 0x00585CBD, 0x00585CC8, 0x00585CD2, 0x00585D5B, 0x00585D66,
         0x00585D70, 0x00585EE8, 0x00585EF3, 0x00585EFD, 0x00585F9B, 0x00585FA6, 0x00585FB0, 0x00586048,
         0x00586053, 0x0058605D, 0x005860E9, 0x005860F4, 0x005860FE, 0x00586187, 0x00586192, 0x0058619C,
         0x00586225, 0x00586230, 0x0058623A, 0x005862C3, 0x005862CE, 0x005862D8, 0x00586361, 0x0058636C,
         0x00586376, 0x005863FF, 0x0058640A, 0x00586414, 0x0058649D, 0x005864A8, 0x005864B2, 0x0058653B,
         0x00586546, 0x00586550, 0x005865DC, 0x005865E7, 0x005865F1, 0x0058667D, 0x00586688, 0x00586692,
         0x0058671E, 0x00586729, 0x00586733, 0x00586890, 0x0058689B, 0x005868A5, 0x0058693A, 0x00586945,
         0x0058694F, 0x005869D8, 0x005869E3, 0x005869ED, 0x00586B9E, 0x00586BA3, 0x00586BAD),
        ("every call (0x00471024, 0x004868c8, 0x004c8db4, 0x0054f64b, 0x0054f76c) passes reset 0: "
         "the defaults' paths of a reset run in no game")),
    "fflush": Unreachable(
        (0x0064C53D,),
        ("its one caller is the BIQ writer (0x00597745 in 0x00597070), which passes the stream it opened, having "
         "returned where the open failed (0x005970b2, its test of fopen's result), so the flush of every stream for "
         "none (_flsall) runs in no game")),
    "map_reset_terrain": Unreachable(
        (0x005EB457, 0x005EB45F, 0x005EB466, 0x005EB475, 0x005EB484, 0x005EB493, 0x005EB497, 0x005EB49E,
         0x005EB4A5, 0x005EB4AC, 0x005EB4B3, 0x005EB4BA, 0x005EB4BF, 0x005EB4F6, 0x005EB507, 0x005EB534),
        ("its one caller is the map's generation (0x005eb58a), which passes ocean (13) and no renumbering: it is "
         "slot 0x78 of the map's vtable and its base's (0x00670120, 0x006707d0) and no function's address else, "
         "and of the code's 45 calls through a slot 0x78 every other one is a tile's or another class's, so the "
         "other terrains (14 to 23's jump table) and the renumbering run in no game (docs/re/map.md, "
         "reset_terrain)")),
    "unit_read": Unreachable(
        (0x005CD0D1, 0x005CD0D5, 0x005CD0D9, 0x005CD0E1, 0x005CD0E9, 0x005CD0F0),
        ("the load reads each UNIT record into a new unit (docs/re/units.md, the UNIT record), whose "
         "escorters are the ten free slots its constructor gives: the loop that lets go of the units "
         "they list (0x005cd0d1) runs in no game")),
    "biq_leader_set_start_unit_count": Unreachable(
        (0x005E4AE5, 0x005E4AFD, 0x005E4B00),
        ("its four calls (the destructor's at 0x0040357e, and 0x00599ed0) pass 0, and no table holds its address: "
         "the allocation of a count's starting units runs in no game (the reader allocates them itself)")),
    "biq_leader_set_start_tech_count": Unreachable(
        (0x005E4A05, 0x005E4A1D),
        ("its two calls (the destructor's at 0x00403575, and 0x00599ec5) pass 0, and no table holds its address: "
         "the allocation of a count's starting techs runs in no game (the reader allocates them itself)")),
    "player_add_airbase": Unreachable(
        (0x00566DB7, 0x00566DBB, 0x00566DC3, 0x00566DCB, 0x00566DD2, 0x00566DD9, 0x00566DEF, 0x00566DF8,
         0x00566E08, 0x00566E11, 0x00566E1D, 0x00566E27, 0x00566E34, 0x00566E4B, 0x00566E55, 0x00566E6A,
         0x00566E70, 0x00566E74, 0x00566E7B, 0x00566E81, 0x00566EA9, 0x00566EAF, 0x00566EB6, 0x00566ECD,
         0x00566ED1, 0x00566EF6, 0x00566EFB, 0x00566F01, 0x00566F08, 0x00566F0F, 0x00566F17, 0x00566F28,
         0x00566FC5, 0x00566FD8, 0x00567005),
        ("both of its callers (0x005b37b8, 0x005d254f) pass -1 for a new airbase: the paths for "
         "an airbase of a given id run in no game; nor does operator new's null result, after "
         "which it returns 0 (out of memory)")),
    "player_add_radar_tower": Unreachable(
        (0x005670E7, 0x005670EB, 0x005670F3, 0x005670FB, 0x00567106, 0x0056711C, 0x00567125, 0x00567135,
         0x0056713E, 0x0056714A, 0x00567154, 0x00567161, 0x00567178, 0x00567182, 0x00567197, 0x0056719D,
         0x005671A1, 0x005671A8, 0x005671AE, 0x005671D6, 0x005671DC, 0x005671E3, 0x005671FA, 0x005671FE,
         0x00567223, 0x00567228, 0x0056722E, 0x00567235, 0x0056723C, 0x00567244, 0x00567255, 0x005672F2,
         0x00567305),
        ("both of its callers (0x005b3866, 0x005d258a) pass -1 for a new radar tower: the paths of the id list's "
         "insertion at a given id run in no game; nor does operator new's null result (out of memory)")),
    "player_add_outpost": Unreachable(
        (0x00567404, 0x00567408, 0x00567410, 0x00567418, 0x00567423, 0x00567439, 0x00567442, 0x00567452,
         0x0056745B, 0x00567467, 0x00567471, 0x0056747E, 0x00567495, 0x0056749F, 0x005674B4, 0x005674BA,
         0x005674BE, 0x005674C5, 0x005674CB, 0x005674F3, 0x005674F9, 0x00567500, 0x00567517, 0x0056751B,
         0x00567540, 0x00567545, 0x0056754B, 0x00567552, 0x00567559, 0x00567561, 0x00567572, 0x0056760F,
         0x00567622),
        ("both of its callers (0x005b3916, 0x005d25c5) pass -1 for a new outpost: the paths of the id list's "
         "insertion at a given id run in no game; nor does operator new's null result (out of memory)")),
    "_findclose": Unreachable(
        (0x0064C282,),
        ("its one caller (0x00593ac0) closes the search that _findfirst returned, which it compared with -1: "
         "FindClose's failure, and the error it sets, run in no game")),
    "button_create": Unreachable(
        (0x0060B066, 0x0060B098),
        ("every caller makes the button in its window, its parent (the 8707 recorded calls all give "
         "one): the null parent's error 3 runs in no game (docs/re/interface.md, button_create); nor does the failed "
         "allocation of its text's copy, error 4 (out of memory)")),
    "_sopen": Unreachable(
        (0x00654F4D, 0x00654FC5, 0x00654FCE, 0x00654FD7, 0x00655020, 0x00655028, 0x00655030, 0x00655034,
         0x0065504E, 0x00655057, 0x0065507A, 0x00655081, 0x00655090, 0x00655096, 0x006550A2, 0x0065510E,
         0x0065511C, 0x00655127),
        ("its one caller (_openfile, 0x00651c44, fopen's) passes the sharing _SH_DENYNO (0x40), the "
         "permission 0x1a4 and the open flags of the game's fopen modes (r, rt, rb, a, a+ and wb: 0, 0x4000, "
         "0x8000, 0x109, 0x10a and 0x8301, so no _O_NOINHERIT, _O_TEMPORARY, _O_SHORT_LIVED, _O_SEQUENTIAL or "
         "_O_RANDOM), with _fmode and _umaskval 0: the C "
         "runtime's paths of the other sharings, permissions and flags run in no game; and a file CreateFileA "
         "opened is a disk file to the platform's GetFileType (hle/src/k32_file.cpp), so its unknown, "
         "character and pipe types never come back")),
    "unit_type_has_ability": Unreachable(
        (0x005E4F0E,),
        ("every caller asks for an ability below 31: the constants of its 150-odd calls and of "
         "the unit's has_ability (0x005bc8b0), which passes its own on, and the general tile "
         "search's filter, its object's +0x18 (0x00a46958), which only the object's static "
         "initialiser sets, to 0 (0x0052bdd1): the path of an ability from 32 runs in no game")),
    "scenario_resize_civilizations": Unreachable(
        (0x0059C1A4, 0x0059C1CC, 0x0059C1E7),
        (_RACE_RESIZE)),
    "biq_civilization_set_city_names": Unreachable(
        (0x005E5DDF, 0x005E5DE7, 0x005E5E04),
        (_RACE_LISTS)),
    "biq_civilization_set_military_leaders": Unreachable(
        (0x005E5E3F, 0x005E5E47, 0x005E5E61),
        (_RACE_LISTS)),
    "biq_civilization_set_scientific_leaders": Unreachable(
        (0x005E5EA5, 0x005E5EAD, 0x005E5ECA),
        (_RACE_LISTS)),
    "_set_osfhnd": Unreachable(
        (0x006522F1, 0x006522F6, 0x006522F9, 0x006522FC, 0x00652301, 0x00652306, 0x00652309),
        ("its mirroring of handles 0 to 2 to SetStdHandle is a console program's only (__app_type "
         "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")")),
    "_free_osfhnd": Unreachable(
        (0x0065236F, 0x00652375, 0x00652378, 0x0065237B, 0x00652380, 0x00652385, 0x00652388),
        ("its clearing of handles 0 to 2 with SetStdHandle is a console program's only (__app_type "
         "1); the game is a GUI program (docs/re/crt.md, \"Not used, or not by the game\")")),
    "sprintf": Unreachable(
        (0x0064A571,),
        ("the string's count starts at 0x7FFFFFFF: _flsbuf runs only after 2 GiB of output")),
    "realloc": Unreachable(
        (0x0064B555, 0x0064B561, 0x0064B57E, 0x0064B586, 0x0064B595, 0x0064B59A, 0x0064B5A8, 0x0064B5B3,
         0x0064B5B5, 0x0064B5D2, 0x0064B5D7, 0x0064B5DB, 0x0064B5E1, 0x0064B5FF, 0x0064B60A, 0x0064B60C,
         0x0064B622, 0x0064B630, 0x0064B634, 0x0064B637, 0x0064B652, 0x0064B65D, 0x0064B669, 0x0064B678,
         0x0064B697, 0x0064B69C, 0x0064B6A0, 0x0064B6A8, 0x0064B6AB, 0x0064B6AE, 0x0064B6BA, 0x0064B6E7,
         0x0064B6EF, 0x0064B708, 0x0064B710, 0x0064B71E, 0x0064B72B, 0x0064B72D, 0x0064B748, 0x0064B74B,
         0x0064B751, 0x0064B767, 0x0064B774, 0x0064B776, 0x0064B791, 0x0064B7A4, 0x0064B7AD, 0x0064B7B4,
         0x0064B7BC, 0x0064B7CB, 0x0064B7E9),
        _SMALL_BLOCKS + ("; and the size-0 blocks before HeapAlloc and HeapReAlloc are dead, as realloc "
         "frees and returns at a size of 0 on entry")),
    "free": Unreachable(
        (0x00649EF6, 0x00649F10, 0x00649F19, 0x00649F36, 0x00649F5D, 0x00649F6C, 0x00649F79, 0x00649F7B),
        _SMALL_BLOCKS),
    "_msize": Unreachable(
        (0x0064F71D, 0x0064F73A, 0x0064F745, 0x0064F748, 0x0064F768, 0x0064F791, 0x0064F79C, 0x0064F79F,
         0x0064F7AC),
        _SMALL_BLOCKS),
    "calloc": Unreachable(
        (0x00653893, 0x0065389E, 0x006538C1, 0x006538D9, 0x006538E1, 0x0065390D, 0x0065390E),
        _SMALL_BLOCKS),
    "_heap_init": Unreachable(
        (0x0064E3F4, 0x0064E406, 0x0064E40B, 0x0064E40F),
        _SMALL_BLOCKS),
    "name_list_sort": Unreachable(
        (0x0061B9B9, 0x0061B9C4, 0x0061B9C8, 0x0061B9D4, 0x0061B9FE, 0x0061BA3B, 0x0061BA55, 0x0061BA5C,
         0x0061BAA5, 0x0061BABF, 0x0061BAC6, 0x0061BAED),
        _INLINED_LIST),
    "list_box_find": Unreachable(
        (0x00618958, 0x0061895F, 0x006189BE, 0x006189C9, 0x006189CD, 0x006189D9),
        _INLINED_LIST + ("; a negative saved index is restored only if the cursor's index was negative, "
         "which the constructor and the seeks never leave")),
    "biq_civilization_base_construct": Unreachable(
        (0x005E5D00, 0x005E5D05, 0x005E5D1E, 0x005E5D23, 0x005E5D3F, 0x005E5D44),
        (
        "the inlined setters free the three name lists only if they are set, and the constructor has just cleared "
        "them")),
    "player_base_construct": Unreachable(
        (0x00558EC3, 0x00558ED8, 0x00558EF5, 0x00558F0A),
        (
        "the loops that free the nodes of the lists at +0x1cd0 and +0x1ed0 run on lists the constructor has just "
        "made empty")),
    "scenario_record_write": Unreachable(
        (0x0059A428,),
        ("dataio_write fails only on an empty block, and set_block has just set a "
         "fixed block")),
    "int_list_reset": Unreachable(
        (0x005E4B50, 0x005E4B51, 0x005E4B5F),
        ("an inlined erase copies the empty range [end, end): its copy loop never runs")),
    "terrain_construct": Unreachable(
        (0x005E8B76, 0x005E8B7A),
        ("the inlined array reset frees its buffer only if it is set, and the "
         "constructor has just cleared it")),
    "noise_map_at": Unreachable(
        (0x005E2245, 0x005E2250),
        ("the clamps of the interpolated value below 0 and above 255: the bilinear weights "
         "of a map's tile keep it in 0..255")),
    "map_make_regions": Unreachable(
        (0x005EDF65, 0x005EDF79, 0x005EDF7B, 0x005EDF7F, 0x005EDF92, 0x005EDFEA, 0x005EE005, 0x005EE056,
         0x005EE05E, 0x005EE06E, 0x005EE073, 0x005EE097, 0x005EE09B, 0x005EE0A5, 0x005EE0AF, 0x005EE0B1,
         0x005EE0B3, 0x005EE0C0, 0x005EE0C4, 0x005EE0CE, 0x005EE0D8, 0x005EE0DA, 0x005EE0DC, 0x005EE0ED,
         0x005EE0F5, 0x005EE0F9, 0x005EE101, 0x005EE13F, 0x005EE162, 0x005EE17F, 0x005EE181, 0x005EE1B0,
         0x005EE1C3, 0x005EE1CF, 0x005EE1E1, 0x005EE235, 0x005EE250, 0x005EE29F, 0x005EE2A7, 0x005EE2B7,
         0x005EE2BC, 0x005EE2EF, 0x005EE2F3, 0x005EE2FD, 0x005EE307, 0x005EE309, 0x005EE30B, 0x005EE317,
         0x005EE31B, 0x005EE325, 0x005EE32F, 0x005EE331, 0x005EE333, 0x005EE344, 0x005EE34C, 0x005EE350,
         0x005EE358, 0x005EE397, 0x005EE3BA, 0x005EE3D7, 0x005EE3DF, 0x005EE3F2, 0x005EE3F4, 0x005EE428),
        ("joining a neighbour's region needs a landmass with 0xffff regions or more, which no map "
         "holds (the function counts only regions with tiles)")),
    "campaign_record_reload": Unreachable(
        (0x004A9618, 0x004A9622),
        "the truncation to 10 entries runs on a vector that has just been emptied"),
    "replay_construct": Unreachable(
        (0x0058B1CE,),
        ("the null result of operator new, after which the original writes through it (a state the "
         "original does not run to its end)")),
}


def exceptions() -> dict[str, Unreachable]:
    """EXCEPTIONS, by function."""
    return dict(EXCEPTIONS)


def share(reached: int, blocks: set[int], missed: set[int], entry: Unreachable) -> float:
    """The share of a function's blocks but those `entry` excuses that its
    states reach (`reached` of `blocks`, all but `missed`)."""
    excused = set(entry.blocks) & blocks
    rest = len(blocks) - len(excused)
    return (reached - len(excused - missed)) / rest if rest else 1.0
