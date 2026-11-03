"""The city screen for the overrides suite (ui.py registers its kinds;
civ3/ui/city_form.cpp, docs/re/interface.md, "The city screen"):

- city-form: the screen (city_form.h) of a city-world (city_queries.py),
  which it needs before it: its vtable's slots that the hand-written
  methods call callbacks, its city one of the world's (its name, order,
  queue and yields the world's, small), shown or not, its surface's jgl
  surface a callback object or none, its food's sprites and boxes, its
  citizens' panel, its texts of the turns, the production queue's box (a
  virtual base whose vbtable gives its window and list), the draft button,
  the mouse's state (the region it was over, the cursor, the tip, the
  rows) and its boxes on the screen; and what its methods reach of the
  game: the advisors' and the map renderer's slots that it calls, the
  game's popup form (city_turn.POPUP_FORM) with its set-up, the
  improvements' icons (a sprite a BLDG record, of a small size) and the
  small icons' sizes;
- city-form-key: a key of the screen's (its cases, others now and then),
  with Shift or Ctrl now and then;
- city-form-city: a city of that screen's world, whose orders and yields
  the screen's setup has initialized;
- city-form-x, city-form-y: a place on the screen, mostly in one of its
  boxes;
- city-form-building: a building of the improvements' list, whose icons
  it draws: one of the city-world's BLDG records (the world made one where
  it had none, as the list has no rows then), with the culture and
  contentment of the editor's range;
- city-form-goods, city-form-good-count: the scenario's GOOD records whose
  names, kinds (bonus, luxury or strategic) and icons the screen shows
  (GOODS of them), and how many there are: none, one, four or all.
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"city-form": 3, "city-form-key": 16, "city-form-x": 10, "city-form-y": 4, "city-form-building": 1, "city-form-goods": 1,
         "city-form-good-count": 4, "city-form-city": 2}
ORDER = ["city-form", "city-form-key", "city-form-x", "city-form-y", "city-form-building", "city-form-goods",
         "city-form-good-count", "city-form-city"]
GUESTS = {"city-form": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("thiscall6", None),
                        ("art_size", None), ("hash_key_index", None))}

FORM_SIZE = 0x99E0
SURFACE = 0x274
OPEN, UNKNOWN_19CF, CITY = 0x19CD, 0x19CF, 0x19EC
SURPLUS_ICON, EATEN_ICON, SURPLUS_BOX, EATEN_BOX = 0x5D8C, 0x5DB8, 0x66EC, 0x66FC
CITIZENS_SIZE, CITIZENS_BOX = 0x577C, 0x66BC
TURNS_TEXTS = 0x9878
TEXTS, TEXTS_END = 0x9850, 0x98C0
HEADINGS = {0x9850, 0x9854, 0x9858, 0x985C, 0x9860, 0x9868, 0x986C, 0x9890, 0x98BC}
CONTROLS = (0x19F0, 0x2798, 0x2E6C, 0x3540, 0x3C14, 0x42E8, 0x49BC, 0x5090, 0x20C4, 0x68BC)
PRODUCTION_LIST, LIST_SHOWN, QUEUE_SHOWN = 0x7C80, 0x19C5, 0x19CC
ICON_WIDTHS = (0x5CF4, 0x5E80)
OLD_ARRAYS = (0x6548, 0x654C, 0x6550, 0x98D0)
BOXES, BOXES_END = 0x66CC, 0x68BC
# The sprites the art's load reads the sizes of after cutting them (the
# city view's, the strategic resources', the production's), by their place
# in the form, with the sizes it cuts them at.
CUT_SPRITES = {0x6338: (0x48, 0x2A), 0x63BC: (0x25, 0x2D), 0x61AC: (0x48, 0x2A), 0x591C: (0x73, 0x5F)}
LABELS_PATH, REGIONS = 0x16B8, 0xBC
ART_PATHS = (0x574, 0x678, 0x77C, 0x880, 0x984, 0xA88, 0xB8C, 0xC90, 0xD94, 0xE98, 0xF9C, 0x10A0, 0x11A4, 0x12A8,
             0x13AC, 0x14B0, 0x15B4, 0x17BC, 0x18C0)
QUEUE_BOX, QUEUE_COUNT, QUEUE_SELECTED = 0x8368, 0x8438, 0x8458
DRAFT_BUTTON = 0x42E8
HOVER, CURSOR_SET, TIP_SHOWN, CITIZENS_DUE, HOVER_CITIZEN, HOVER_ROW = 0x96C0, 0x96C4, 0x96B4, 0x96B5, 0x96B8, 0x96BC
LIST_BOX, PANEL_BOX, MODEL_BOX, SCROLL = 0x684C, 0x683C, 0x670C, 0x96AC
BUILDING_CULTURE, BUILDING_HAPPY = 0x98, 0xB4
PLAYER_QUEUE, PLAYER_ERA, PLAYER_RATES = 0x10B0, 0xF4, 0x1A4
GOOD_SIZE, GOOD_TYPE, GOODS, GOOD_COUNTS = 0x5C, 0x3C, 12, (0, 1, 4, 12)
KEYS = (0x2E, 0x1B, 0x0D, 0x25, 0x64, 0x70, 0x75, 0x27, 0x66, ord("G"), ord("Q"), ord("S"), ord("A"), ord("B"),
        ord("H"), ord("X"))


def d(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def place(lay, st, data) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def table(lay, st, slots: dict[int, int]) -> int:
    data = Sparse(max(slots) + 4)
    for at, v in slots.items():
        data[at:at + 4] = d(v)
    return place(lay, st, data)


def box(rng: random.Random) -> bytes:
    left, top = rng.randrange(0, 600), rng.randrange(0, 500)
    return b"".join(d(v) for v in (left, top, left + rng.choice((0, 30, 120, 300)), top + rng.choice((0, 20, 60))))


def form(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
         ctx: dict) -> int:
    from . import city_turn
    q = ctx.get("city-query")
    if q is None:
        raise RuntimeError("a city-form needs a city-world before it")
    data = Sparse(FORM_SIZE)
    data[0:4] = d(table(lay, st, {0x4: guests["thiscall1"], 0x110: guests["window_run"], 0x124: guests["thiscall0"],
                                   0x128: guests["thiscall0"]}))
    e = edge if edge is not None else rng.choices(range(3), (6, 2, 1))[0]
    data[OPEN] = 1 if e == 2 else 0
    data[UNKNOWN_19CF] = rng.randrange(2)
    # Its city one on the map (the world puts some off it now and then,
    # which no game has: the screen takes their units' tips from nowhere).
    on_map = [c for c, t in zip(q["cities"], q["city_tiles"]) if t is not None] or q["cities"]
    city = q["cities"][q["own"]] if e != 1 and q["city_tiles"][q["own"]] is not None else rng.choice(on_map)
    data[CITY:CITY + 4] = d(city)
    # The tiles about the city's own (tile.h's city_area, 0x6c): mostly in
    # its area, now and then in another city's or in none (-1), where the
    # world leaves them in none.
    # The tiles' lists of units (unit_queries' tile_units), which a city's
    # world without units leaves as the image has it, unconstructed (zeros):
    # empty as constructed, its slots none, its last and its no-unit -1, so
    # that a tile's walk of its units ends at once rather than at none.
    from . import invariants, unit_queries
    no_unit = "tile_units" in places and invariants.Memory(st.writes).read(places["tile_units"] + unit_queries.NO_UNIT, 4)
    # The city's own tile has a stack of a few (whose units the screen's
    # list counts, count_units_at's stub answering a few): a chain of slots
    # (the next's index, the unit's id) from the tile's head.
    if "tile_units" in places and no_unit in (None, bytes(4)):
        tile = q["city_tiles"][q["cities"].index(city)]
        n = rng.randrange(1, 5) if tile is not None else 0
        slots = place(lay, st, b"".join(d(k + 1 if k + 1 < n else -1) + d(k) for k in range(n))) if n else 0
        for off, v in ((unit_queries.LIST_SLOTS, slots), (unit_queries.LIST_LAST, n - 1), (unit_queries.NO_UNIT, -1)):
            st.write(places["tile_units"] + off, d(v))
        st.write(places["tile_units"] + 0x14, d(n))
        if n:
            st.write(tile + unit_queries.TILE_UNIT, d(0))
    m = ctx.get("world-map")
    if m is not None and e != 1:
        from . import unit_queries
        cid, cx, cy = q["own"], q["x"], q["y"]
        for dy in range(-4, 5):
            for dx in range(-4, 5):
                if (dx + dy) & 1 or abs(dx) + abs(dy) > 4 or not (dx or dy):
                    continue
                if 0 <= cx + dx < m["width"] and 0 <= cy + dy < m["height"]:
                    t = unit_queries.tile_of(m, cx + dx, cy + dy)
                    area = rng.choices((cid, rng.randrange(len(q["cities"])), -1), (6, 1, 2))[0]
                    st.write(t + 0x6C, area.to_bytes(2, "little", signed=True))
    # The city's order and its queue's orders of the world's records, its
    # yields small.
    # An order is of a record the world has: an improvement only where it
    # has buildings (type 1), else a unit (2) or none (0).
    def order(types: tuple[int, ...]) -> bytes:
        t = rng.choice(tuple(t for t in types if t != 1 or q["n"]))
        return d(rng.randrange(q["n"]) if t == 1 else rng.randrange(q["types"]) if t == 2 else 0) + d(t)
    st.write(city + 0x4C, order((0, 1, 2, 2)))
    # And the other cities' of the world, which the screen opens on too.
    from . import invariants
    mem = invariants.Memory(st.writes)
    for other in q["cities"]:
        if other != city and mem.read(other + 0x4C, 8) is None:
            st.write(other + 0x4C, order((0, 1, 2, 2)))
    # The shields toward an improvement beyond the order's (city.h, 0x3b8),
    # which the production's cost adds, of each city where unset.
    for other in q["cities"]:
        if mem.read(other + 0x3B8, 4) is None:
            st.write(other + 0x3B8, d(rng.choice((0, 0, 0, 10, 24, 48))))
    for k in range(12):
        st.write(city + 0x244 + 4 * k, d(rng.choice((0, 1, 2, 3, 5, 9, -1))))
    st.write(city + 0x44, d(rng.choice((0, 10, 95, 300))))
    # Its improvements' pollution and its size, which the screen draws an
    # icon for each of (city_total_pollution, the citizens): what a city's
    # turn leaves, not the world's random bytes (a size of billions now and
    # then), on which the drawing loops never end.
    st.write(city + 0x48, d(rng.choice((0, 0, 1, 2, 5, 12, 40))))
    st.write(city + 0x138, d(rng.choice((1, 3, 4, 7, 8, 12, 13, 20, 31))))
    # Its citizens, whose specialists' shields the turns to build a unit add
    # (city_turns_to_build), and the CTZN records they are of.
    st.write(city + city_turn.CITY_CITIZENS, citizens(rng, lay, st))
    unit_queries.scenario_array(st, places, ctx, "citizens", place(lay, st, city_turn.records(
        rng, city_turn.CTZNS, city_turn.CTZN_SIZE, ((city_turn.CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2))),))),
        city_turn.CTZNS)
    small_numbers(rng, st, q)
    # The world's PRTO records' count, which the city-world leaves alone:
    # what the production's checks go through.
    st.write(places["scenario_unit_type_count"], d(q["types"]))
    # Its food stored, the culture it earns and its players' culture in it.
    st.write(city + 0x40, d(rng.choice((0, 5, 20, 60))))
    st.write(city + 0x13C, d(rng.choice((0, 0, 1, 3, 20))))
    for k in range(32):
        st.write(city + 0x140 + 4 * k, d(rng.choice((0, 5, 10, 99, 100, 1500))))
    count = rng.randrange(10)
    st.write(city + 0x1F8, d(count))
    for k in range(9):
        st.write(city + 0x1FC + 8 * k, order((1, 2)))
    # The players' copied queues (player.h, 0x10b0), which a paste puts in
    # the city: orders of the world's records, as a copy leaves them.
    from .city_queries import PLAYER_SIZE as player_size
    for p in range(3):
        for k in range(9):
            st.write(places["players"] + player_size * p + PLAYER_QUEUE + 8 * k, order((1, 2)))
    # The surface's jgl surface: its state (slot 0xc0), clip's reset (0xc4)
    # and width (0xd8), or none.
    jgl = 0 if rng.random() < 0.1 else place(lay, st, d(table(lay, st, {0xC0: guests["surface_color_key"],
                                                                       0xC4: guests["thiscall0"],
                                                                       0xD8: guests["surface_width"]})) + bytes(0x3C))
    data[SURFACE + 4:SURFACE + 8] = d(jgl)
    # The food's sprites (their width and height) and boxes.
    for sprite in (SURPLUS_ICON, EATEN_ICON):
        data[sprite + 0x18:sprite + 0x20] = d(rng.choice((0, 8, 16, 40))) + d(rng.choice((8, 16)))
    data[SURPLUS_BOX:SURPLUS_BOX + 16] = box(rng)
    data[EATEN_BOX:EATEN_BOX + 16] = box(rng)
    data[CITIZENS_SIZE:CITIZENS_SIZE + 8] = d(rng.choice((800, 1024))) + d(rng.choice((600, 768)))
    data[CITIZENS_BOX:CITIZENS_BOX + 16] = box(rng)
    for k in range(3):
        data[TURNS_TEXTS + 4 * k:TURNS_TEXTS + 4 * k + 4] = d(place(lay, st, rng.choice((b"Turns:\0", b"\0", b"turn\0"))))
    # The production queue's box, a virtual base: its vbtable's 4 its
    # window, its 8 its list's fields, both inside the screen.
    window_offset, list_offset = 0x40, rng.choice((0, 0x10))
    data[QUEUE_BOX:QUEUE_BOX + 4] = d(place(lay, st, d(0) + d(window_offset) + d(list_offset)))
    # Below 2, which taking all but the first off would loop on, as the
    # stub of the queue's change leaves it.
    data[QUEUE_COUNT + list_offset:QUEUE_COUNT + list_offset + 4] = d(rng.choice((0, 1)))
    data[QUEUE_SELECTED + list_offset:QUEUE_SELECTED + list_offset + 4] = d(rng.randrange(-1, 5))
    # Its controls: shown (4, with 0), hidden (8) and redrawn (0x124); the
    # draft button among them.
    control = table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"], 0x124: guests["thiscall0"]})
    for at in CONTROLS:
        data[at:at + 4] = d(control)
    # The production list's virtual base, its window past it, and whether it
    # and the queue are shown.
    data[PRODUCTION_LIST:PRODUCTION_LIST + 4] = d(place(lay, st, d(0) + d(0x20)))
    data[PRODUCTION_LIST + 0x20:PRODUCTION_LIST + 0x24] = d(control)
    data[QUEUE_BOX + window_offset:QUEUE_BOX + window_offset + 4] = d(control)
    data[LIST_SHOWN] = rng.randrange(2)
    data[QUEUE_SHOWN] = rng.randrange(2)
    # The texts it draws, the headings now and then none.
    for at in range(TEXTS, TEXTS_END, 4):
        if at in HEADINGS and rng.random() < 0.2:
            data[at:at + 4] = d(0)
            continue
        data[at:at + 4] = d(place(lay, st, rng.choice((b"Food\0", b"%\0", b"\0", b"per turn\0"))))
    # The widths of the commerce's and the pollution's icons, and the boxes
    # of the screen's panels, which its layout sets (0x66cc up to the
    # controls at 0x68bc, 16 bytes each).
    for at in ICON_WIDTHS:
        data[at:at + 4] = d(rng.choice((0, 4, 12, 30)))
    for at in range(BOXES, BOXES_END, 16):
        data[at:at + 16] = box(rng)
    # The sizes of the sprites the art's load cuts and then lays its
    # buttons out by (their width and height at 0x18), which a failed cut
    # leaves as the form had them: none yet, or those of an earlier load.
    for at, size in CUT_SPRITES.items():
        data[at + 0x18:at + 0x20] = d(0) + d(0) if rng.random() < 0.5 else d(size[0]) + d(size[1])
    # Its map of the mouse's regions (0xbc): their array of 0x20-byte
    # entries (0x50), its room (0x54) and the regions in it (0x58), which the
    # art's load adds to (region_map_add, 0x0062ad20) and grows when full;
    # none yet, or the screen's own thirteen, each without its text. It grows
    # by ten (0x0062a830), into an array of new[] whose count is before it.
    # The thirteen are where the load lays them (city_form_load_art): the
    # food's two boxes, the halves of another, six boxes and the icons beside
    # three of them (0x20 bytes each: the rectangle at 4, the id at 0x18 and
    # a copy of its line at 0x1c).
    room = rng.choice((10, 20, 30))
    used = rng.choice((0, 0, 13 if room > 13 else 0))
    entries = bytearray(0x20 * room)
    rects = []
    if used:
        def field(at: int) -> int:
            return int.from_bytes(bytes(data[at:at + 4]), "little", signed=True)

        def rect_of(at: int) -> tuple[int, int, int, int]:
            return field(at), field(at + 4), field(at + 8), field(at + 0xC)
        l, t, r, b = rect_of(0x66CC)
        mid = (r - l) // 2 + l if r >= l else -((l - r) // 2) + l
        rects = [rect_of(0x66FC), rect_of(0x66EC), (mid, t, r, b), (l, t, mid, b)]
        rects += [rect_of(0x671C + 0x10 * k) for k in range(6)]
        for at in (0x671C, 0x672C, 0x673C):
            x = field(at + 8) + 0xF
            w, h = rng.choice(((0x1E, 0x1E), (0x12, 0x14)))
            rects.append((x, field(at + 4), x + w, field(at + 4) + h))
        for k, rc in enumerate(rects):
            text = place(lay, st, b"Region tip\0") if rng.random() < 0.8 else 0
            entries[0x20 * k + 4:0x20 * k + 0x20] = b"".join(d(v) for v in rc) + d(0) + d(k) + d(text)
    regions = place(lay, st, d(room) + bytes(entries)) + 4
    data[REGIONS + 0x50:REGIONS + 0x5C] = d(regions) + d(room) + d(used)
    # The files it read its art and its texts from last (0x104-byte paths),
    # which its art's load reads anew where the scenario's resolves to
    # another: none yet, as the form's first load finds them, or another
    # scenario's.
    other = rng.random() < 0.3
    for at in ART_PATHS + (LABELS_PATH,):
        path = b"C:\\Civ3\\Conquests\\Scenarios\\X\\Art\\%x.pcx" % at if other and rng.random() < 0.7 else b""
        data[at:at + len(path) + 1] = path + b"\0"
    # The mouse's state and the boxes it tests.
    data[HOVER:HOVER + 4] = d(rng.choice((-1, 0, 0x10, 0x17)))
    data[CURSOR_SET] = rng.randrange(2)
    data[TIP_SHOWN] = rng.randrange(2)
    data[CITIZENS_DUE] = rng.randrange(2)
    data[HOVER_CITIZEN:HOVER_CITIZEN + 8] = d(rng.choice((-1, 0, 1))) + d(rng.choice((-1, 0, 2)))
    data[SCROLL:SCROLL + 4] = d(rng.choice((0, 1)))
    for at in (LIST_BOX, PANEL_BOX, MODEL_BOX):
        data[at:at + 16] = box(rng)
    # What the methods reach of the game.
    st.write(places["advisors"], d(table(lay, st, {0x114: guests["thiscall0"]})))
    st.write(places["map_grid_object"], d(table(lay, st, {0x110: guests["thiscall0"]})))
    # Its sprites of the resources (map_resource_sprite, 0x004cd290: those of
    # the map at 0x3eac, the small ones at 0x3eb0), one of each GOOD record,
    # their widths and heights at 0x18 as cut.
    for at, size in ((0x3EAC, 0x32), (0x3EB0, 0x18)):
        sprites = Sparse(0x2C * GOODS)
        for k in range(GOODS):
            sprites[0x2C * k + 0x18:0x2C * k + 0x20] = d(size) + d(size)
        st.write(places["map_grid_object"] + at, d(place(lay, st, sprites)))
    popup = Sparse(0x2140)
    popup[0:4] = d(table(lay, st, {0x170: guests["thiscall6"]}))
    st.write(city_turn.POPUP_FORM, d(place(lay, st, popup)))
    icons = Sparse(0x2C * max(q["n"], 1))
    for b in range(max(q["n"], 1)):
        icons[0x2C * b + 0x18:0x2C * b + 0x20] = d(rng.choice((16, 32))) + d(rng.choice((16, 32)))
    st.write(places["building_icons"], d(place(lay, st, icons)))
    for name in ("maintenance_icon", "tourism_icon", "culture_icon", "happy_icon"):
        st.write(places[name] + 0x10, d(rng.choice((0, 4, 12))))
        st.write(places[name] + 0x24, d(rng.choice((0, 6))))
    # The difficulty levels' cost factors (their 0x68), which the owner's
    # food cost factor reads by the game's level (its 0x2c).
    levels = Sparse(0x7C * 8)
    for k in range(8):
        levels[0x7C * k + 0x68:0x7C * k + 0x6C] = d(rng.choice((0, 1, 10, 20)))
    unit_queries.scenario_array(st, places, ctx, "difficulties", place(lay, st, levels), 8)
    st.write(places["game"] + 0x2C, d(rng.randrange(8)))
    # The players' spare copies of each resource (their 0x1618), which the
    # strategic resources' counts show.
    from .city_queries import PLAYER_SIZE
    spare = place(lay, st, bytes(rng.randrange(4) for _ in range(64)))
    for k in range(32):
        st.write(places["players"] + PLAYER_SIZE * k + 0x1618, d(spare))
    # Their eras, which the screen's art is of, and their rates of luxury,
    # science and tax in tenths, which add up to ten, where the city world
    # leaves them unset.
    from . import invariants
    mem = invariants.Memory(st.writes)
    for k in range(32):
        p = places["players"] + PLAYER_SIZE * k
        if mem.read(p + PLAYER_ERA, 4) is None:
            st.write(p + PLAYER_ERA, d(rng.randrange(4)))
        if mem.read(p + PLAYER_RATES, 12) is None:
            lux = rng.choice((0, 0, 1, 2, 4))
            sci = rng.randrange(11 - lux)
            st.write(p + PLAYER_RATES, d(lux) + d(sci) + d(10 - lux - sci))
    # The picture that pcx_read's stub gives its art (hall_of_fame.HOF_IMAGE):
    # its width and height (slots 0xd8 and 0xdc), of a size from ART_SIZE.
    from . import gen_overrides, hall_of_fame
    image = table(lay, st, {0xD8: guests["art_size"], 0xDC: guests["art_size"]})
    st.write(hall_of_fame.HOF_IMAGE, d(place(lay, st, d(image) + bytes(0x3C))))
    st.write(gen_overrides.ART_SIZE, d(rng.choice((0, 22, 50, 100, 200))))
    # The arrays of sprites its art deletes and makes anew: none, or one of
    # a deleting destructor (slot 0).
    old = table(lay, st, {0: guests["thiscall1"]})
    for at in OLD_ARRAYS:
        data[at:at + 4] = d(0 if rng.random() < 0.5 else place(lay, st, d(old)))
    ctx["city-form"] = {"boxes": [CITIZENS_BOX, LIST_BOX, PANEL_BOX], "data": data, "regions": rects}
    return place(lay, st, data)


def citizens(rng: random.Random, lay, st) -> bytes:
    """A city's citizens' id list (id_list.h, as city_turn.citizens makes
    them), each of one of the CTZN records: none past them, which the turns
    to build would add the shields of."""
    from . import city_turn
    count = rng.randrange(7)
    block = lay.place(city_turn.CITIZEN_SIZE * count, 0) if count else 0
    items = []
    for i in range(count):
        data = Sparse(city_turn.CITIZEN_SIZE)
        data[0x20] = 0 if rng.random() < 0.8 else rng.randrange(1, 256)
        # Its two bytes after (0 when made; the first the tile it works,
        # by its index about the city, which the screen's tip reads), its
        # mood (1 when made), its slot, and the rest as made (city.h).
        data[0x21:0x23] = bytes((rng.choice((0, 0, rng.randrange(1, 21))), 0))
        data[0x128:0x13C] = d(rng.choice((0, 1, 1, 2))) + d(0) + d(0) + d(-1) + d(i)
        data[0x13C:0x140] = d(rng.randrange(city_turn.CTZNS))
        data[0x140:0x148] = d(rng.randrange(4)) + d(-1)
        st.write(block + city_turn.CITIZEN_SIZE * i, data)
        items.append(0 if rng.random() < 0.05 else block + city_turn.CITIZEN_SIZE * i + city_turn.CITIZEN_ITEM)
    slots = place(lay, st, b"".join(d(-1) + d(i) for i in items)) if items else 0
    return d(lay.place(0x20, 0)) + d(slots) + d(-1) + d(0) + d(count - 1) + d(max(count, 1))


def small_numbers(rng: random.Random, st, q: dict) -> None:
    """The world's buildings' culture and contentment (BLDG's 0x98 and
    0xb4), an icon each on the improvements' list: the editor's small
    numbers, not the world's random bytes; and the names of the buildings
    and unit types (BLDG's 0x44, PRTO's 0x8), which the production's line
    copies, where the world leaves them unnamed."""
    from . import invariants
    mem = invariants.Memory(st.writes)
    if q["types_at"] is not None:
        for t in range(q["types"]):
            if mem.read(q["types_at"] + 0x138 * t + 8, 1) is None:
                st.write(q["types_at"] + 0x138 * t + 8, (b"Unit %d" % t).ljust(32, b"\0"))
    if q["buildings_at"] is None:
        return
    for b in range(q["n"]):
        st.write(q["buildings_at"] + BUILDING_CULTURE + 0x110 * b, d(rng.choice((0, 0, 1, 2, 3, 5))))
        st.write(q["buildings_at"] + BUILDING_HAPPY + 0x110 * b, d(rng.choice((0, 0, 1, 2, 3))))
        if mem.read(q["buildings_at"] + 0x110 * b + 0x44, 1) is None:
            st.write(q["buildings_at"] + 0x110 * b + 0x44, (b"Building %d" % b).ljust(32, b"\0"))


def building(rng: random.Random, st, places: dict[str, int], ctx: dict) -> int:
    from . import city_queries
    q = ctx.get("city-query")
    if q is None or q["buildings_at"] is None:
        raise RuntimeError("a city-form-building needs a city-world before it")
    if q["n"] == 0:
        # A world of one building, in the room the world left for it.
        st.write(q["buildings_at"], city_queries.buildings(rng, 1, city_queries.KNOWN, q["goods"], False))
        st.write(places["scenario_building_count"], d(1))
        q["n"] = 1
        small_numbers(rng, st, q)
    return rng.randrange(q["n"])


def point(rng: random.Random, ctx: dict, axis: int, edge: int | None) -> int:
    f = ctx.get("city-form")
    if f is None:
        raise RuntimeError("a city-form point needs a city-form before it")
    if axis == 0 and edge is not None and edge >= 4:
        # The fixed panels are placed relative to the background picture,
        # rather than any of the form's stored boxes (mouse_move).
        data = f["data"]
        left = (1024 - int.from_bytes(bytes(data[CITIZENS_SIZE:CITIZENS_SIZE + 4]), "little")) // 2
        top = (768 - int.from_bytes(bytes(data[CITIZENS_SIZE + 4:CITIZENS_SIZE + 8]), "little")) // 2
        x, y = ((0xE0, 0x210), (0xA0, 0x210), (0x120, 0x210), (0x120, 0x240),
                (0xA0, 0x2D0), (1, 1))[edge - 4]
        f["fixed-point"] = (left + x, top + y)
    if "fixed-point" in f:
        return f["fixed-point"][axis] & M32
    e = edge if edge is not None else rng.choices(range(4), (3, 2, 2, 1))[0]
    if e == 3:
        # Anywhere, or now and then in one of its mouse's regions (the same
        # one for both axes, where the state has them).
        # Or in one of its controls' boxes (0x66cc to 0x68bc), which the
        # mouse's moves test one by one.
        if "boxes_all" not in f:
            data = f["data"]
            f["boxes_all"] = [tuple(int.from_bytes(bytes(data[at + 4 * j:at + 4 * j + 4]), "little", signed=True)
                                    for j in range(4)) for at in range(BOXES, BOXES_END, 16)]
        regions = (f.get("regions") or []) + f["boxes_all"]
        if regions and rng.random() < 0.75:
            if axis == 0 or "region" not in f:
                f["region"] = rng.randrange(len(regions))
            rc = regions[f["region"]]
            return rng.randrange(rc[axis], max(rc[axis + 2], rc[axis] + 1)) & M32
        return rng.randrange(1024 if axis == 0 else 768)
    at = f["boxes"][e]
    lo = int.from_bytes(bytes(f["data"][at + 4 * axis:at + 4 * axis + 4]), "little", signed=True)
    hi = int.from_bytes(bytes(f["data"][at + 8 + 4 * axis:at + 12 + 4 * axis]), "little", signed=True)
    return rng.randrange(lo, max(hi, lo) + 1) & M32


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "city-form":
        return form(rng, lay, st, edge, guests, places, ctx)
    if base == "city-form-city":
        q = ctx["city-query"]
        return q["cities"][q["own"]] if edge == 0 else rng.choice(q["cities"])
    if base == "city-form-key":
        k = KEYS[edge] if edge is not None else rng.choice(KEYS)
        return k | rng.choice((0, 0, 0, 0x10000, 0x20000))
    if base == "city-form-goods":
        # Each record's fields (biq/resource.h): its name and Civilopedia
        # key, its type, its icon among the map's sprites of the resources
        # (one of each record, as the game's art has), the advance it needs
        # and its yields.
        data = Sparse(GOOD_SIZE * GOODS)
        for g in range(GOODS):
            at = GOOD_SIZE * g
            data[at:at + 4] = d(0)
            data[at + 4:at + 0x1C] = (b"Good %d" % g).ljust(24, b"\0")
            data[at + 0x1C:at + 0x3C] = (b"GOOD_%d" % g).ljust(32, b"\0")
            data[at + GOOD_TYPE:at + GOOD_TYPE + 4] = d(rng.randrange(3))
            data[at + 0x40:at + 0x48] = d(rng.choice((0, 160, 400))) + d(rng.choice((0, 10, 300)))
            data[at + 0x48:at + 0x4C] = d(rng.choice((g, rng.randrange(GOODS))))
            data[at + 0x4C:at + 0x50] = d(rng.choice((-1, -1, 3)))
            for f in (0x50, 0x54, 0x58):
                data[at + f:at + f + 4] = d(rng.choice((0, 0, 1, 2)))
        return place(lay, st, data)
    if base == "city-form-good-count":
        return GOOD_COUNTS[edge if edge is not None else rng.randrange(len(GOOD_COUNTS))]
    if base == "city-form-building":
        return building(rng, st, places, ctx)
    if base in ("city-form-x", "city-form-y"):
        return point(rng, ctx, 0 if base == "city-form-x" else 1, edge)
    raise ValueError(base)
