"""What the game's functions give their callers, as their stubs answer
(#270): a game stub that returns a value answers what the real function can
return, not what the queue of results gives (gen_overrides.RESULT), which
is any dword. #267 found stubs answering ranks, counts, booleans and indices
that no game function returns, which the original then used; a state that
holds such an answer is one that no game makes (README.md, "Reachable
states").

Each game stub whose function's callers read its result declares the range
of that result (Returns), as the function gives it. The tester refuses a
stub without one where the original's callers read what the function leaves
in eax (gen_overrides.check_answers, from the recompiler's analysis of the
callers' reads, registers.py), and checks every answer at the stub's
returns: one outside the range traps the state on both sides (check()), so
a stub whose own code answers beyond its range fails its tests rather than
testing a state that no game makes. A stub whose body is only a result from
the queue gets its range's code (fit()), which maps the result into the
range, keeping a result that is in it.
"""

from __future__ import annotations

from dataclasses import dataclass

# Where the state's memory is: the data regions and the stacks (harness.DATA
# to harness.CODE_BASE), where every object a test makes is. A pointer that a
# stub answers points there.
STATE_LO, STATE_HI = 0x20000000, 0x30000000


@dataclass(frozen=True)
class Returns:
    """The result of a game function as its callers read it: `part` of eax
    (eax, ax, or al for a C++ bool or char, whose callers read al only),
    a signed value from `lo` to `hi`, or one of `values`; from `lo` to one
    less than the dword at the global `count` (civ3_names.h), a record's
    index below the scenario's count of them, which the state sets; or
    with `pointer`, an address in the state's memory (null too where
    `null`). `why` says where the range comes from."""
    lo: int = 0
    hi: int = 0
    part: str = "eax"
    values: tuple[int, ...] = ()
    pointer: bool = False
    null: bool = False
    count: str = ""
    why: str = ""

    def __post_init__(self):
        bits = {"eax": 32, "ax": 16, "al": 8}[self.part]
        if not self.pointer and not self.count:
            lo, hi = (min(self.values), max(self.values)) if self.values else (self.lo, self.hi)
            if not -(1 << (bits - 1)) <= lo <= hi < 1 << (bits - 1):
                raise ValueError(f"a {self.part} result from {lo} to {hi}")

    def holds(self, v: int) -> bool:
        """Whether the dword `v` in eax is an answer in the range."""
        bits = {"eax": 32, "ax": 16, "al": 8}[self.part]
        v &= (1 << bits) - 1
        if self.pointer:
            return v == 0 and self.null or STATE_LO <= v < STATE_HI
        v -= (v >> (bits - 1)) << bits
        return v in self.values if self.values else self.lo <= v <= self.hi


def span(lo: int, hi: int, why: str = "", part: str = "eax") -> Returns:
    return Returns(lo, hi, part, why=why)


def one_of(*values: int, why: str = "", part: str = "eax") -> Returns:
    return Returns(part=part, values=tuple(values), why=why)


def index(count: str, why: str = "", none: bool = False) -> Returns:
    """A record's index below the dword at the global `count`, or -1 too
    where `none`."""
    return Returns(-1 if none else 0, part="eax", count=count, why=why)


def pointer(why: str = "", null: bool = False) -> Returns:
    return Returns(pointer=True, null=null, why=why)


# A C++ bool: 0 or 1 in al, which is all its callers read.
def boolean(why: str = "") -> Returns:
    return Returns(0, 1, "al", why=why)


# The labels that fit() and check() use, which no stub's own body has.
FIT_LABELS, CHECK_LABELS = ("93", "94", "95"), ("96", "97")


def has_labels(body: tuple[str, ...], labels: tuple[str, ...]) -> bool:
    return any(isinstance(line, str) and line.rstrip(":") in labels and line.endswith(":") for line in body)


def _load(r: Returns) -> list[str]:
    """Code that puts the part of eax that callers read, sign- or
    zero-extended as the range's sign wants, in eax (after a push eax)."""
    if r.part == "eax":
        return []
    ext = "movsx" if (min(r.values) if r.values else r.lo) < 0 else "movzx"
    return [f"{ext} eax, {r.part}"]


def fit(r: Returns) -> tuple[str, ...]:
    """Code that maps a result in eax into the range, keeping one in it:
    else the range's lowest value plus the result modulo the range's size
    (unsigned), or the value at that index of `values`. It keeps every
    register but eax and the flags."""
    if r.pointer:
        raise ValueError("a pointer is no result from the queue")
    if r.count:
        # The range's size is the count less lo; with none at all, lo.
        return ("push edx", "push ecx", f"mov ecx, dword ptr [{{{r.count}}}]", f"cmp eax, {r.lo}", "jl 94f",
                "cmp eax, ecx", "jl 95f", "94:", f"sub ecx, {r.lo}", "jle 93f", "xor edx, edx", "div ecx",
                f"lea eax, [edx{r.lo:+#x}]", "jmp 95f", "93:", f"mov eax, {r.lo}", "95:", "pop ecx", "pop edx")
    if r.values:
        out = ["push edx", "push ecx"]
        for v in r.values:
            out += [f"cmp eax, {v & 0xFFFFFFFF:#x}", "je 95f"]
        out += ["xor edx, edx", f"mov ecx, {len(r.values)}", "div ecx"]
        for k, v in enumerate(r.values):
            out += [f"cmp edx, {k}", "jne 94f", f"mov eax, {v & 0xFFFFFFFF:#x}", "jmp 95f", "94:"]
        return tuple(out + ["95:", "pop ecx", "pop edx"])
    size = r.hi - r.lo + 1
    if r.part != "eax":
        # Only the part is read: the rest is what the real function leaves,
        # which the stub leaves as 0.
        mask = {"ax": 0xFFFF, "al": 0xFF}[r.part]
        out = [f"and eax, {mask:#x}"]
        if r.lo < 0:
            out += [f"movsx eax, {r.part}"]
    else:
        out = []
    if size >= 1 << 32:
        return tuple(out)
    return tuple(out + [f"cmp eax, {r.lo}", "jl 94f", f"cmp eax, {r.hi}", "jle 95f", "94:", "push edx", "push ecx",
                        "xor edx, edx", f"mov ecx, {size:#x}", "div ecx", f"lea eax, [edx{r.lo:+#x}]", "pop ecx",
                        "pop edx", "95:"])


def check(r: Returns) -> list[str]:
    """Code that traps (ud2) unless eax holds an answer in the range, which
    it keeps, as every register; only the flags change."""
    if r.pointer:
        ok = ["push eax"] + (["test eax, eax", "jz 97f"] if r.null else []) + \
            [f"sub eax, {STATE_LO:#x}", f"cmp eax, {STATE_HI - STATE_LO:#x}", "jb 97f", "ud2", "97:", "pop eax"]
        return ok
    out = ["push eax"] + _load(r)
    if r.count:
        out += [f"cmp eax, {r.lo}", "jl 96f", "je 97f", f"cmp eax, dword ptr [{{{r.count}}}]", "jl 97f", "96:", "ud2"]
    elif r.values:
        for v in r.values:
            out += [f"cmp eax, {v & 0xFFFFFFFF:#x}", "je 97f"]
        out += ["ud2"]
    else:
        out += [f"cmp eax, {r.lo}", "jl 96f", f"cmp eax, {r.hi}", "jle 97f", "96:", "ud2"]
    return out + ["97:", "pop eax"]


def is_ret(line) -> bool:
    return isinstance(line, str) and (line == "ret" or line.startswith("ret "))


def checked(body: tuple[str, ...], r: Returns) -> tuple[str, ...]:
    """`body` with the range's check before each of its returns."""
    if has_labels(body, CHECK_LABELS):
        raise ValueError(f"a stub's body has one of the labels {CHECK_LABELS}, which the range's check uses")
    out = []
    for line in body:
        if is_ret(line):
            out += check(r)
        out.append(line)
    return tuple(out)


# The ranges of the families of results.
MOST = 0x7FFFFFFF


def count(why: str) -> Returns:
    """A count, amount, cost, size or strength: never negative."""
    return span(0, MOST, why)


def player(why: str, none: bool = True) -> Returns:
    """One of the 32 players, or none (-1)."""
    return span(-1 if none else 0, 31, why)


# The errors of the interface's functions (docs/re/jgl.md, "Error codes used
# across the interface"), 0 for none.
INTERFACE_ERRORS = (0, 1, 2, 3, 4, 6, 7, 0xD, 0x10, 0x17, 0x18, 0x19, 0x1C)


def status(why: str) -> Returns:
    return one_of(*INTERFACE_ERRORS, why=why)


def this(why: str = "") -> Returns:
    return pointer(why or "the object it constructs (this)")


# The answers of the game stubs whose functions' callers read their results
# (gen_overrides.check_answers), by stub. Where the code of a function
# shows only some of its results (the rest passed on from deeper calls), the
# range is those it shows, each one the game gives.
RETURNS: dict[str, Returns] = {
    # The C runtime.
    "_heap_init": span(0, 1, "1 with the heap made, else 0"),
    "_msize": count("a block's size"),
    # Who holds a tile.
    "building_owner_at": player("the owner of the building there, or none"),
    "city_owner_at": player("the owner of the city there, or none"),
    "combat_occupier_at": player("the player whose units hold the tile, or none"),
    "occupier_at": player("the player whose units hold the tile, or none"),
    "map_military_owner_at": player("the owner of a military unit there, or none"),
    "race_player": player("the player of the civilization, or none (its search of the players)"),
    "diplomacy_form_choose_player": player("the player chosen to meet, or none"),
    "main_screen_choose_player": player("the player chosen, or none (cancelled)"),
    # The interface's making and drawing: an error (docs/re/jgl.md).
    "button_create": status("0, 3 for no parent, 4 for no heap, or window_create's error (docs/re/interface.md)"),
    "window_create": status("0 or its steps' errors (the window's base and its surface's)"),
    "window_set_bounds": status("0 or 4"),
    "window_set_rect": status("window_create's result, or 0x10"),
    "font_table_create": status("0, 3, 4 or a font's error"),
    "text_field_create": status("0, 3 or window_create's error"),
    "popup_clear_choices": status("0 or 4"),
    "popup_set_cancel_text": status("0, 3 or 4"),
    "sprite_from_surface": status("0, 7, 0x10 or the jgl's error"),
    "sprite_draw": status("0, 7, 0x10 or the jgl surface's error"),
    "leader_art_start": status("sprite_draw's error"),
    "surface_init": status("0 or the jgl surface's error"),
    "pcx_read": status("0 or the file's or the surface's error"),
    "context_menu_set_state": status("0 or the window's error"),
    "context_menu_check": one_of(0, 0xB, why="0, or 0xb for an item out of range"),
    "list_box_draw": one_of(0, 7, why="0, or 7 where it has no surface"),
    # The popup's choices' members (civ3/ui/popup_choices_parts.cpp).
    "list_part_set_allocation": one_of(0, 4, why="0, or 4 where the heap has no block"),
    "list_part_set_arena": one_of(0, 4, why="0, or 4 where the heap has no block"),
    "choice_grid_prepare": one_of(0, 4, why="0, or the list part setter's 4"),
    "choice_grid_set_arena": one_of(0, 4, why="0, or the list part setter's 4"),
    "choice_grid_layout": status("0 or a measure's error"),
    "radio_list_measure": status("0 or the fonts' error"),
    "check_box_measure": status("0 or the fonts' error"),
    "text_field_layout": status("0 or a measure's error"),
    "cursor_update": span(0, 1, "the jgl's pump of a message (slot 0x12c): whether there was one"),
    "surface_draw_text": count("the x after the text (its x for none), or 3 for an error"),
    "surface_draw_text_centered": count("the x after the text, or 3 (an error)"),
    "surface_draw_text_right": count("the x after the text, or 3 (an error)"),
    "surface_draw_text_fit": count("the x after the text"),
    "surface_draw_text_in": count("surface_draw_text_in_rect's height"),
    "surface_draw_text_in_rect": count("the text's height, 0, or 3 (an error)"),
    "surface_draw_text_lines": count("the lines' height"),
    "surface_wrap": count("the lines the text wraps to (docs/re/interface.md)"),
    "surface_text_width": count("a text's width in pixels"),
    "font_text_width": count("a text's width in pixels, 0 without a font"),
    "surface_line_height": span(1, MOST, "a font's height: every font has one"),
    "window_contains": span(0, 1, "whether the point is in the window"),
    "window_shown": span(0, 1, "whether the window is shown"),
    "sounds_on": span(0, 1, "whether the sounds are on (setne)"),
    "sound_is_playing": span(0, 1, "whether the sound plays"),
    "play_named_sound": status("0 or the sound's error"),
    # The objects it makes or finds.
    "continent_construct": this(),
    "popup_construct": this(),
    "sprite_construct": this(),
    "surface_construct": this(),
    "font_get": pointer("a font of the table"),
    "font_table_get": pointer("a font of the table"),
    "terrain_name": pointer("its TERR record's name"),
    "terrain_landmark_name": pointer("its TERR record's landmark name"),
    "player_civ_adjective": pointer("its civilization's adjective, a text of its record"),
    "player_civ_formal_name": pointer("its civilization's formal name, a text of its record"),
    "player_civ_noun": pointer("its civilization's noun, a text of its record"),
    "city_add_citizen": pointer("the citizen added to the list, or null where the list cannot grow", null=True),
    "player_create_city": pointer("the new city, or null", null=True),
    "player_spawn_unit": pointer("the new unit, or null", null=True),
    "unit_find_transport": pointer("the transport it should board, or null (units::find_transport)", null=True),
    "unit_found_city": pointer("the new city, or null (units::found_city)", null=True),
    "find_nearest_city": pointer("the nearest city, or null", null=True),
    "player_city_for_message": pointer("a city of the player, or null", null=True),
    "main_screen_unit_at": pointer("the unit shown at the tile, or null", null=True),
    "tile_effects_remove": span(-(1 << 31), MOST, "what its vector's erase leaves, an effect or a count of "
                                                  "either sign, which one caller keeps in a local"),
    # Records' indices.
    "city_bombard_building": index("scenario_building_count", "the building destroyed, or none", none=True),
    "city_naval_bombard_building": index("scenario_building_count", "the building destroyed, or none", none=True),
    "city_requires_improvement_to_grow": index("scenario_building_count",
                                               "the improvement it needs to grow, or none (cities::"
                                               "requires_improvement_to_grow)", none=True),
    "city_upgrade_type": index("scenario_unit_type_count", "the type it upgrades to, or none", none=True),
    "unit_upgrade_type": index("scenario_unit_type_count", "the type it upgrades to, or none", none=True),
    "player_best_unit": index("scenario_unit_type_count", "the best type, or none", none=True),
    "player_hut_unit_type": index("scenario_unit_type_count", "the type a hut gives"),
    "civilopedia_tech_of_link": index("scenario_tech_count", "the tech of a link, or none", none=True),
    "player_best_tech_from": index("scenario_tech_count", "the tech to steal, or none", none=True),
    "player_choose_research": index("scenario_tech_count", "its next research, or none", none=True),
    "player_suggest_research": index("scenario_tech_count", "the AI's suggestion, or none", none=True),
    "tile_resource_visible_to": index("scenario_good_count", "the resource the player sees, or none", none=True),
    "culture_opinion": span(0, 3, "an opinion of the CULT records (five in the rules), as the moods' worlds have"),
    "civilopedia_link": count("an entry's index in its civilopedia's table"),
    # Counts, amounts and strengths.
    "city_air_defence": count("a strength"),
    "city_bombard_defence": count("a strength"),
    "city_naval_bombard_defence": count("a strength"),
    "city_change_moods": count("the citizens changed"),
    "city_citizen_at": span(-1, MOST, "a citizen's id in the city's list, or none"),
    "city_count_citizens_of_race": count("a count of citizens"),
    "city_count_improvements_with_flag": count("a count of improvements"),
    "city_count_on_continent": count("a count of cities"),
    "city_form_list_row_at": span(-1, MOST, "the row under the point, or none"),
    "city_improvement_gold": count("an improvement's cost over a divisor"),
    "city_improvement_shields": count("a quarter of an improvement's cost, or 0"),
    "city_largest_adjacent_sea": span(-1, 0xFFFF, "a landmass beside it, or none"),
    "map_largest_adjacent_sea": span(-1, 0xFFFF, "a landmass beside the tile, or none"),
    "city_order_cost": count("the cost of its order"),
    "city_remove_population": count("the number of citizens taken (cities::remove_population)"),
    "city_resisting_citizens": count("a count of citizens"),
    "city_tourism": one_of(0, 2, 4, 6, 8, 10, 12, 14, why="0, or 2 to 14 by the wonder's age"),
    "city_unit_experience": one_of(1, 2, why="regular, or veteran (the only levels its code gives)"),
    "city_wealth_income": count("the gold of building wealth"),
    "count_units_at": count("a count of units"),
    "culture_building_points": count("a building's culture"),
    "date_units_at_turn": count("the date's time units at a turn"),
    "fighter_air_bombard_targets": count("a count of targets"),
    "game_ai_trade_margin": count("the difficulty's margin of the AI's trades"),
    "history_years_since": count("the years since the book's year (history::years_since)"),
    "map_commerce_yield_at": count("a tile's commerce"),
    "map_food_yield_at": count("a tile's food"),
    "map_shield_yield_at": count("a tile's shields"),
    "map_resource_count": count("a count of the resource"),
    "map_river_defence_bonus": count("a bonus in percent"),
    "player_ai_propaganda_target": span(-1, MOST, "a city's id, or none"),
    "player_ai_sabotage_target": span(-1, MOST, "a city's id, or none"),
    "player_cities_corruption": count("its cities' corruption"),
    "player_cities_gold": count("its cities' gold"),
    "player_gold_paid": count("the gold it pays"),
    "player_improvements_maintenance": count("a maintenance in gold"),
    "player_units_maintenance": count("a maintenance in gold"),
    "player_war_weariness": count("a weariness"),
    "player_count_resource_offers": count("a count of offers"),
    "player_improvement_cost": span(1, MOST, "a cost, at least 1"),
    "player_unit_cost": span(1, 2000, "a cost, at least 1: a PRTO's shield cost (1000 at most, data/limits.toml) "
                                      "times its difficulty's cost factor / 10 (20 at most in the install's files)"),
    "player_optimal_city_count": span(1, MOST, "at least 1 (players::optimal_city_count)"),
    "player_research_turns": span(0, 9999, "0 for no tech, else at least 1, 9999 without science"),
    "player_tech_depth": count("a tech's depth"),
    "player_anarchy_length": span(1, MOST, "the turns of anarchy"),
    "trade_net_resource_amount": count("a count of the resource"),
    "tile_mining_bonus": count("a TERR record's mining bonus"),
    "tile_road_bonus": count("a TERR record's road bonus"),
    "unit_army_bonus": count("a bonus"),
    "unit_icon_index": count("an icon's index"),
    # The records' sizes.
    "game_record_size": count("a record's size"),
    "history_record_size": count("a record's size"),
    "map_world_record_size": count("a record's size"),
    "player_record_size": count("a record's size"),
    "replay_record_size": count("a record's size"),
    "scenario_record_size": count("a record's size"),
    "save_game": count("the bytes written, or 0 (save::save_game)"),
    "scenario_load_from_stream": count("the scenario's size, or 0 (biq::load_from_stream)"),
    "scenario_save_to_stream": count("the scenario's size, or 0 (biq::save_to_stream)"),
    # Choices, screens and loads.
    "campaign_screen_show": span(0, 1, "the screen's result (0x1aa4), which it clears first and its callers ask "
                                       "for 1 [guess: 1 for a campaign chosen]"),
    "foreign_advice_pending": span(0, 1, "whether there is advice (0, or 0 incremented)"),
    "game_set_up": span(0, 1, "whether the new game was set up"),
    "game_setup_is_playable": span(0, 1, "whether the GAME section allows the civilization"),
    "game_start": count("the game's quit code (ui::game_start)"),
    "game_city_site_ok": span(-1, MOST, "a site's value, -1 for none (ai::city_site_value)"),
    "game_preferences_for": span(-(1 << 31), MOST, "the player's preferences, a dword of flags"),
    "load_game_check": span(0, 1, "whether to load again"),
    "save_file_dialog": span(0, 1, "whether a file was chosen"),
    "main_screen_confirm_population_unit": span(0, 1, "the ABANDONBASE popup's choice"),
    "main_screen_tile_from_point": span(0, 1, "whether the point is on a tile"),
    "map_city_site_blocked": one_of(0, 2, 3, 4, 5, why="a SiteBlocked code (map_placement.h)"),
    "map_colony_blocked": span(0, 6, "1, 6, or map_city_site_blocked's code"),
    "map_direction": span(1, 8, "a direction, 1 to 8"),
    "unit_bombard_direction": span(-1, MOST, "-1 for a network air strike, otherwise map_neighbor_index's "
                                             "0x005e6d20 search index below the computed range squared, or -1"),
    "mp_lobby_run": span(0, 3, "the lobby's result, 0 to 3 (ui::game_start's cases)"),
    "mp_session_run": span(0, 5, "the session's result, 0 to 5 (ui::game_start's cases)"),
    "path_finder_find": span(-1, MOST, "a path's length, or -1 for none"),
    "player_ai_adjust_value": span(-(1 << 31), MOST, "the value it is given, of either sign, by a draw and the "
                                                      "attitude's percentages"),
    "player_ai_map_value": count("a map's value"),
    "player_ai_tech_value": count("a tech's value"),
    "player_can_research": span(0, 1, "whether the player can research the tech"),
    "player_setup_screen_run": span(0, 1, "1 when done, else cancelled (new_game.cpp's screen_done)"),
    "player_third_of_relation_1": player("a third player with the relation, or none (diplomacy_value.cpp's third_of)"),
    "popup_show": span(-(1 << 31), MOST, "a choice's value, as its caller added them, or -1, 0 or an error "
                                         "(ui::popup_show)"),
    "scenario_load": span(-1, 1, "whether the scenario loaded [guess: -1 and 0 failures]"),
    "scenario_load_default": span(-1, 1, "the default rules' load, as scenario_load"),
    "scenario_reload": span(-1, 1, "the scenario's load, as scenario_load"),
    "serialize_game_data": count("the records' size, or 0"),
    "text_open": span(0, 1, "0 where the text's section opened [guess: 1 where not]"),
    "text_read_line": pointer("the line, or null at the section's end", null=True),
    "trade_net_set_unit_path": span(0, 8, "the path's first direction (its table at 0x0068d68c), 0 for none"),
    "unit_ai_seek_city": span(0, 8, "a path's first direction, or 0 (units::ai_seek_city)"),
    "unit_ai_seek_victory_location": span(0, 8, "a path's first direction, or 0"),
    "unit_after_win": one_of(2, 3, 4, why="2, 3 or 4, the codes its returns give"),
    "unit_disembark_passengers": span(0, 0, "0 at both its returns"),
    "world_setup_run": span(-1, 1, "the screen's result, -1 cancelled (ui::world_setup_run)"),
    # And those that only some tests' worlds reach.
    "get_popup_form": pointer("the popup form (0x009d9d48)"),
    "map_resource_sprite": pointer("a sprite of its table"),
    "map_message_rect": pointer("its rectangle, a member"),
    "culture_compare_text": pointer("a text of its table"),
    "government_leader_title": pointer("a government's leader title, a text of its record"),
    "player_leader_possessive": pointer("a leader's possessive, a text of its record"),
    "player_leader_name": pointer("a leader's name, a text of its record"),
    "scenario_era_name": pointer("an era's name, a text of its record"),
    "main_gui_command_tooltip": pointer("a command's tooltip, a text of its table"),
    "scenario_resolve": pointer("the path it resolves, its argument"),
    "text_buffer_check_ptr": pointer("the label within the text buffer, the buffer's start, or none",
                                     null=True),
    "civilopedia_good_construct": this(),
    "civilopedia_building_construct": this(),
    "civilopedia_terrain_construct": this(),
    "civilopedia_worker_job_construct": this(),
    "civilopedia_section_construct": this(),
    "airfield_construct": this(),
    "flc_player_construct": this(),
    "table_construct": this(),
    "outpost_construct": this(),
    "radar_tower_construct": this(),
    "malloc": pointer("a block, or null", null=True),
    "calloc": pointer("a block, or null", null=True),
    "realloc": pointer("a block, or null", null=True),
    "operator_new": pointer("a block, or null", null=True),
    "building_text_kind": one_of(5, 10, 11, why="10 for a wonder, else 11, or 5 for a small wonder"),
    "foreign_advice_arg": span(0, 2, "the foreign advisor's kind of advice (0x3754), of the three that "
                                     "foreign_advice_text tells apart [guess: no other]"),
    "player_leader_gender": span(0, 1, "a leader's gender"),
    "player_color": span(0, 0xFFFFFF, "a colour, three bytes of the palette's"),
    "save_size": count("the save's size"),
    "surface_wrap_line": count("the lines a text wraps to"),
    "surface_wrap_text": count("the lines a text wraps to"),
    "popup_choices_value": span(-(1 << 31), MOST, "a choice's value, as its caller added it, or 0"),
    # And those whose callers read no result but through pointers (the
    # recompiler's "maybe"), whose code gives only these.
    "button_set_default_fonts": one_of(0, 3, why="0, or 3 (an interface error)"),
    "popup_set_heading_fonts": one_of(0, 3, why="0, or 3 (an interface error)"),
    "text_param_int": one_of(0, 3, why="0, or 3 (an interface error)"),
    "text_param_string": one_of(0, 3, why="0, or 3 (an interface error)"),
    "window_set_cursor": one_of(0, 3, why="0, or 3 (an interface error)"),
    "window_set_font": one_of(0, 3, why="0, or 3 (an interface error)"),
    "button_set_tooltip": one_of(0, 4, why="0, or 4 (no heap)"),
    "process_text_snippet": one_of(0, 3, 0xE, why="0, 3 or 0xe, the codes its returns give"),
    "sound_mixer_set_volume": one_of(0, 0xA, why="0, or 0xa, the codes its returns give"),
    "continent_reset": span(0, 1, "a flag (sete)"),
    "player_check_elimination": span(0, 1, "whether the player was eliminated"),
    "date_format": span(0, 0, "0 at its return"),
    "trade_net_set_up": span(0, 0, "0 at its return"),
    "unit_row_destruct": span(0, 0, "0 at its return"),
    "window_move": span(0, 0, "0 at its return"),
    "window_set_cursor_image": span(0, 0, "0 at its returns"),
}


# The functions that give a C++ bool, 0 or 1 in al, of which their callers
# read al alone (registers.py): their tests, flags and searches.
BOOLS = (
    "advisor_quip", "advisors_can_close", "animation_info_has", "campaign_chosen", "campaign_record_add",
    "campaign_record_all_won", "citizen_update_resistance", "city_can_conduct_espionage", "city_can_draft",
    "city_can_take_outside_shields", "city_can_teleport", "city_confirm_production_switch", "city_destroy_building",
    "city_draft", "city_draw_units", "city_form_draw_highlighted_yields", "city_form_hover_lists",
    "animation_complete", "city_has_improvements", "city_has_special_bombard_defence", "city_has_unprotected_improvement", "city_next_in_queue", "city_reaches_capital", "city_tile_in_area",
    "culture_advisor_advice", "domestic_advisor_advice", "foreign_advice_text", "game_check_victory",
    "game_has_setup_kind", "game_setup_has_alliances", "game_wonder_built", "gamespy_connect", "hash_table_look_up",
    "labels_load", "main_menu_new_game", "main_screen_confirm_disband", "main_screen_confirm_sacrifice",
    "main_screen_confirm_upgrade", "main_screen_hides_unit", "main_screen_is_human", "main_screen_issue_command",
    "main_screen_mode_target", "main_screen_move_unit", "main_screen_show_tile", "main_screen_tile_on_screen",
    "main_screen_unit_on_screen", "main_screen_watches_unit_at", "map_camp_site_ok", "map_has_fresh_water",
    "map_lake_within", "map_near_fresh_water", "map_resource_site_ok", "map_river_within", "map_sea_direction",
    "military_advisor_advice", "mp_check_current_combat", "mp_fight", "mp_holds_unit", "mp_unit_busy",
    "navigator_draw", "palace_can_upgrade", "path_finder_in_range", "path_finder_tile_defended", "player_ai_demand_tribute",
    "player_ai_offer_demand", "player_ai_offer_gift", "player_ai_offer_peace", "player_ai_offer_trade",
    "player_ai_propose_trade", "player_ai_would_meet_with", "player_can_build_improvement", "player_can_build_unit",
    "player_can_do_worker_job", "player_can_import_from", "player_capture_city", "player_exchanges_resource_with",
    "player_has_resources_for_job", "player_has_wonder", "player_imports_resource", "player_in_game",
    "player_is_enemy_unit", "player_roll_to_declare_war", "player_trade_route_to", "player_uses_received_resource", "player_would_trade_tech",
    "science_advisor_advice", "screens_busy", "trade_advisor_advice", "trade_net_connected",
    "trade_net_tile_connected", "unit_add_escorter", "unit_ai_wait_for_escorts", "unit_can_build_road_to_tile",
    "unit_can_move", "unit_can_pillage", "unit_check_bombard_target", "unit_check_rebase_target",
    "unit_has_military_ability", "unit_in_contact_with", "unit_prepare_bombard", "unit_prepare_nuke", "unit_site_unclaimed",
)
RETURNS |= {n: boolean("a C++ bool, of which its callers read al") for n in BOOLS}


# The answers of the callbacks that stand for one game method each
# (gen_overrides.CALLBACKS), whose callers read their results; the generic
# ones (thiscall1, ...) answer none (gen_overrides.GENERIC_CHECK).
CALLBACK_RETURNS: dict[str, Returns] = {
    "jgl_hwnd": span(-(1 << 31), MOST, "the window's handle, which only Windows reads"),
    "jgl_width": span(1, 0x7FFF, "the window's width (docs/re/jgl.md, GetWidth)"),
    "jgl_height": span(1, 0x7FFF, "the window's height (docs/re/jgl.md, GetHeight)"),
    "jgl_is_rgb565": span(0, 0, "IsRGB565, always 0 (docs/re/jgl.md)"),
    "surface_color_key": span(0, 0xFFFF, "a surface's colour key, a 16-bit colour"),
    "surface_width": span(0, 0x7FFF, "a surface's width"),
    "surface_height": span(0, 0x7FFF, "a surface's height"),
    "advisor_kind": span(0, 6, "one of the six advisors, or 6 for none (advisors.h)"),
    "tile_bool1": boolean("a tile's test of a player's (map.h's Tile slots)"),
    "tile_bool0": span(0, 1, "a tile's test, 0 or 1 (map.h's Tile slots)"),
    "tile_overlays_any": span(-(1 << 31), MOST, "a tile's overlays as a player knows them, a dword of flags"),
    "tile_dword0": span(-(1 << 31), MOST, "a tile's dword field (its features' flags, ...)"),
    "tile_byte0": span(-128, 127, "a tile's byte field (its rivers, its territory), in al", part="al"),
    "tile_territory": span(0, 31, "the tile's territory, a player or none (0), in al", part="al"),
    "tile_word0": span(-0x8000, 0x7FFF, "a tile's word field (an id, -1 for none), in ax", part="ax"),
    "tile_nibble0": span(0, 15, "four bits of a tile's terrain"),
    "tile_stage": one_of(0, 2, 3, 4, why="`version` where it is 2 to 4, else 0"),
    "player_attitude": span(-362, 362, "a hostility, within half the map's width and height (players::"
                                       "attitude_toward), the largest map's 362"),
    "player_mood": span(0, 4, "0 to 4 (player.h's mood_toward)"),
    "player_relation_score": span(0, 0x7FF8, "8 times half the sum of two counts of declarations of war and 1 "
                                             "(players::relation_score, docs/re/diplomacy.md's relations[0]), "
                                             "a multiple of 8, which its stub keeps"),
    "player_eight": span(8, 8, "8 (player.h's eight)"),
    "player_best_government": index("scenario_government_count", "the GOVT the AI would pick, or none", none=True),
    "city_best_worker_tile_slot": span(0, 20, "a tile of its area, 1 to 20, or 0 (city.h's best_worker_tile)"),
    "city_defenders_wanted": count("the defenders the AI wants in it (city.h)"),
    "unit_escorts_needed": span(1, 3, "the escorters it wants, 1 to 3 (unit.h's escorts_needed)"),
    "unit_count_2c": count("a count its slot 0x2c keeps, from 0"),
    "unit_tile_value": count("slot 0x2c's count, halved, raised by 2 or 4, or 0"),
    "city_level": span(0, 1, "whether it is a metropolis, or a city or larger (city.h)"),
    "city_method_6c": span(0, 1, "0 or 1 at its returns"),
    "city_count_44": count("a count its slot 0x44 keeps, from 0"),
    "city_supported_units": count("the units of its owner whose home it is (city.h)"),
    "city_instruct_worker": span(0, 0xE, "no orders, or a worker's job state, 2 to 0xe (unit.h's State)"),
    "player_compare_races": span(0, 100, "50, 100 or the mean of the flavours' affinities below 100"),
    "window_run": span(0, 1, "0, or 1 where the loop ran (the window's run, 0x0061cc50)"),
    "popup_can_show": span(0, 1, "whether the popup is shown (popup.h's can_show)"),
    "surface_dc": span(-(1 << 31), MOST, "a device context's handle, which only Windows reads"),
    "surface_lock_bits": pointer("the surface's pixels (docs/re/jgl.md, LockBits)"),
    "record_size": count("a record's bytes (player.h's record_size)"),
    "civ_free_tech": index("scenario_tech_count", "one of its free techs, or none (civilization.h)", none=True),
    "player_tech_value": count("the AI's value of a tech"),
    "player_map_value": count("the value of a map"),
    "player_consider_trade": one_of(0x24, 0x25, 0x26, 0x27, 0x28, 0x2A, 0x2B, 0x2C,
                                    why="the AI's answer to a deal (players::consider_trade's answers)"),
    "civ_has_trait": span(0, 1, "0 or 1, its bit of the traits (civilization.h)"),
    "civ_aggression": span(-2, 2, "its aggression adjusted by the game's settings (civilization.h)"),
    "thiscall0_ok": status("a popup's showing (its slot 0x184): mostly 0, else an error"),
    "menu_run": span(-1, 6, "a context menu's item, or none (-1)"),
    "thiscall0_type": span(-1, 2, "a city's choice of a unit type: none, or one of the world's first three"),
    "thiscall2_type": span(-1, 2, "a city's choice of a unit type: none, or one of the world's first three"),
    "city_unit_type_choice": one_of(-1, 0, 1, why="a city's choice of a unit type: none, or one of the first two"),
    "thiscall0_landmass": span(0, 3, "a unit's sea: one of the world's four landmasses"),
    "player_choice_of_research": span(-1, 5, "an AI's choice of research: a tech of the world's, its count, or none"),
    "player_unit_to_disband": pointer("a unit to disband, or none", null=True),
    "map_record": span(0, 7, "the scenario's GOOD count, as the map's resources' counts hold"),
    "map_site_value": one_of(-1, *range(1, 13), why="a site's value, -1 for none, else above 0 "
                                                     "(ai::city_site_value), small"),
    "map_hut_site_ok": span(0, 1, "whether a hut may stand there, a bool"),
    "map_has_fresh_water_guest": boolean("whether the tile has fresh water"),
    "tile_terrain_index": span(0, 13, "one of the 14 terrains"),
    "tile_player_index": span(-1, 31, "the owner of the tile's city or building, or none"),
    "tile_terrain_rule": span(-1, 13, "a terrain to turn it into, or none"),
    "nuke_terrain_rule": span(-(1 << 31), MOST, "TERR's pollution_effect (0x74), read as a signed dword "
                                               "without a clamp by its reader and tile_terrain_rule_74"),
    "record_write": span(0, 0x3C, "the bytes a record's write wrote"),
    "dataio_write": count("the bytes written, or 0 (player.h's write)"),
    "dataio_read": count("the bytes read, or 0 (player.h's read)"),
    "campaign_read": count("the bytes the campaigns' record read"),
}
