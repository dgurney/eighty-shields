"""The overrides tests whose states may still depend on the bytes they do
not write (the fill check, README.md, "Reachable states"; #268): by group,
how many of a whole run's states may, and why. A whole run fails a listed
group with more such states, and an entry whose group has fewer (stale),
so that the list only shrinks; a filtered run, which lays the tester's code
out otherwise, fails the unlisted groups alone.

Each is traced as far as its reason says and not yet fixed in its
generator; none is a known way of the game's own, whose bytes are the
state's (gen_overrides.STALE_HEAP, STALE_STACK and STALE_BELOW_PLAYERS)."""

from __future__ import annotations

_STUB_LOG = "a stub's call log takes bytes the state leaves to the fill"
_FILE_COPY = ("the record bytes the writer copies into its file include some the state leaves to the fill, in "
              "too few bytes for the copy check to tell")

EXCEPTIONS: dict[str, tuple[int, str]] = {
    "override city_ai_set_production": (12, "the order chosen is an unset local (read at 0x004371a8): the cheapest "
                                            "defender or the AI's choice finds nothing, which no city of a real "
                                            "game does (every scenario's Workers and a defender), in states not "
                                            "yet traced to why; and a read of a city's player at 0x0055d114"),
    "pcx": (9, _STUB_LOG + ": the decoder's reads past its input's end (0x0062fd1a, 0x0062fd2e)"),
    "override scenario_save_to_stream": (7, _FILE_COPY),
    "text": (7, _STUB_LOG + ": search_path_buffer past its string"),
    "override city_add_building_if_done": (6, "a player's field at 0x2e56 (0x004b98c1) and the queue's next "
                                              "order's answer (0x0064a824, a stack local)"),
    "override player_check_elimination": (6, "the network players' records (0x0056943b) and a big buffer's bytes "
                                             "(0x0056905d)"),
    "override scenario_write_file": (3, _FILE_COPY),
    "override city_ai_choose_production": (3, "a player's field at 0x2f90 (0x0055df1c)"),
    "override city_form_show": (3, "the window's run (0x0042174d) reads the form's bytes the state leaves"),
    "override unit_step": (2, "temp_str past its string, which the step's message formats"),
    "override city_ai_manage": (2, "the defenders wanted (0x00434230) and the improvement cost's answer "
                                   "(0x00434708)"),
    "override main_screen_issue_command": (2, "a unit's fields (0x004db473, 0x005c082b)"),
    "override player_consider_trade": (2, "a player's field at 0x63a8 (0x0043900a) and a deal's (0x00441923)"),
    "override unit_type_has_action": (2, "eax as the caller left it, which a type of no such action returns"),
    "override city_form_mouse_move": (1, "a popup's answer kept on the stack (0x0041e463)"),
    "override trade_net_set_unit_path": (1, "a register read at 0x0058120b"),
    "override biq_game_setup_write": (1, _FILE_COPY),
    "override advisor_quip": (1, "prefs_value's string (0x0042b19d)"),
    "override biq_tech_read": (1, "a flags byte the reader ORs into (0x005e872a)"),
    "override city_add_or_remove_improvement": (1, "a player's field at 0x21e0 (0x004ad657)"),
    "override city_build_costliest": (1, "the order chosen is an unset local (read at 0x00436cee), as "
                                         "city_ai_set_production's"),
    "override player_declare_war": (1, "a player's field at 0x4f7c (0x00501f77)"),
}
