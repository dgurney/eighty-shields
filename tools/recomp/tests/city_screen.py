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
- city-form-x, city-form-y: a place on the screen, mostly in one of its
  boxes;
- city-form-building: a building of the improvements' list, whose icons
  it draws: one of the city-world's BLDG records (the world made one where
  it had none, as the list has no rows then), with the culture and
  contentment of the editor's range;
- city-form-goods, city-form-good-count: the scenario's GOOD records whose
  names and kinds the screen shows (GOODS of them, their bytes names but
  for their type, +0x3c, bonus, luxury or strategic), and how many there
  are: none, one, four or all.
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"city-form": 3, "city-form-key": 16, "city-form-x": 4, "city-form-y": 4, "city-form-building": 1, "city-form-goods": 1,
         "city-form-good-count": 4}
ORDER = ["city-form", "city-form-key", "city-form-x", "city-form-y", "city-form-building", "city-form-goods",
         "city-form-good-count"]
GUESTS = {"city-form": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("thiscall6", None),
                        ("art_size", None))}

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
BOXES, BOXES_END = 0x66CC, 0x6778
QUEUE_BOX, QUEUE_COUNT, QUEUE_SELECTED = 0x8368, 0x8438, 0x8458
DRAFT_BUTTON = 0x42E8
HOVER, CURSOR_SET, TIP_SHOWN, CITIZENS_DUE, HOVER_CITIZEN, HOVER_ROW = 0x96C0, 0x96C4, 0x96B4, 0x96B5, 0x96B8, 0x96BC
LIST_BOX, PANEL_BOX, MODEL_BOX, SCROLL = 0x684C, 0x683C, 0x670C, 0x96AC
BUILDING_CULTURE, BUILDING_HAPPY = 0x98, 0xB4
PLAYER_QUEUE = 0x10B0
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
    city = q["cities"][q["own"]] if e != 1 else rng.choice(q["cities"])
    data[CITY:CITY + 4] = d(city)
    # The city's order and its queue's orders of the world's records, its
    # yields small.
    # An order is of a record the world has: an improvement only where it
    # has buildings (type 1), else a unit (2) or none (0).
    def order(types: tuple[int, ...]) -> bytes:
        t = rng.choice(tuple(t for t in types if t != 1 or q["n"]))
        return d(rng.randrange(q["n"]) if t == 1 else rng.randrange(q["types"]) if t == 2 else 0) + d(t)
    st.write(city + 0x4C, order((0, 1, 2, 2)))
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
    st.write(places["scenario_citizens"], d(place(lay, st, city_turn.records(
        rng, city_turn.CTZNS, city_turn.CTZN_SIZE, ((city_turn.CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2))),)))))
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
    # of the screen's panels.
    for at in ICON_WIDTHS:
        data[at:at + 4] = d(rng.choice((0, 4, 12, 30)))
    for at in range(BOXES, BOXES_END, 16):
        data[at:at + 16] = box(rng)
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
    st.write(places["scenario_difficulties"], d(place(lay, st, levels)))
    st.write(places["game"] + 0x2C, d(rng.randrange(8)))
    # The players' spare copies of each resource (their 0x1618), which the
    # strategic resources' counts show.
    from .city_queries import PLAYER_SIZE
    spare = place(lay, st, bytes(rng.randrange(4) for _ in range(64)))
    for k in range(32):
        st.write(places["players"] + PLAYER_SIZE * k + 0x1618, d(spare))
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
    ctx["city-form"] = {"boxes": [CITIZENS_BOX, LIST_BOX, PANEL_BOX], "data": data}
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
        data[0x13C:0x140] = d(rng.randrange(city_turn.CTZNS))
        st.write(block + city_turn.CITIZEN_SIZE * i, data)
        items.append(0 if rng.random() < 0.05 else block + city_turn.CITIZEN_SIZE * i + city_turn.CITIZEN_ITEM)
    slots = place(lay, st, b"".join(d(-1) + d(i) for i in items)) if items else 0
    return d(rng.getrandbits(32)) + d(slots) + d(-1) + d(0) + d(count - 1) + d(max(count, 1))


def small_numbers(rng: random.Random, st, q: dict) -> None:
    """The world's buildings' culture and contentment (BLDG's 0x98 and
    0xb4), an icon each on the improvements' list: the editor's small
    numbers, not the world's random bytes."""
    if q["buildings_at"] is None:
        return
    for b in range(q["n"]):
        st.write(q["buildings_at"] + BUILDING_CULTURE + 0x110 * b, d(rng.choice((0, 0, 1, 2, 3, 5))))
        st.write(q["buildings_at"] + BUILDING_HAPPY + 0x110 * b, d(rng.choice((0, 0, 1, 2, 3))))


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
    e = edge if edge is not None else rng.choices(range(4), (3, 2, 2, 1))[0]
    if e == 3:
        return rng.randrange(1024 if axis == 0 else 768)
    at = f["boxes"][e]
    lo = int.from_bytes(bytes(f["data"][at + 4 * axis:at + 4 * axis + 4]), "little", signed=True)
    hi = int.from_bytes(bytes(f["data"][at + 8 + 4 * axis:at + 12 + 4 * axis]), "little", signed=True)
    return rng.randrange(lo, max(hi, lo) + 1) & M32


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "city-form":
        return form(rng, lay, st, edge, guests, places, ctx)
    if base == "city-form-key":
        k = KEYS[edge] if edge is not None else rng.choice(KEYS)
        return k | rng.choice((0, 0, 0, 0x10000, 0x20000))
    if base == "city-form-goods":
        data = Sparse(GOOD_SIZE * GOODS)
        data[0:len(data)] = (b"Name\0" * GOOD_SIZE * GOODS)[:len(data)]
        for g in range(GOODS):
            data[GOOD_SIZE * g + GOOD_TYPE:GOOD_SIZE * g + GOOD_TYPE + 4] = d(rng.randrange(3))
        return place(lay, st, data)
    if base == "city-form-good-count":
        return GOOD_COUNTS[edge if edge is not None else rng.randrange(len(GOOD_COUNTS))]
    if base == "city-form-building":
        return building(rng, st, places, ctx)
    if base in ("city-form-x", "city-form-y"):
        return point(rng, ctx, 0 if base == "city-form-x" else 1, edge)
    raise ValueError(base)
