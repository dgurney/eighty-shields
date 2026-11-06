"""The map's view for the overrides suite (ui.py registers its kinds;
civ3/ui/map_renderer.cpp, map_view.cpp and animator.cpp,
docs/re/interface.md, "The map's renderer"):

- map-view: the map_zoomed byte, 0 or 1, and the map-world's own vtable
  (gen_overrides' map words), whose lookups of a tile are copies of the
  game's (map_tile_xy, map_tile_unchecked) and whose zoom (slot 0x28) reads
  the map_zoomed byte as the game's does, which every drawing asks; it needs a map-world before it;
- map-renderer: the renderer (map_renderer.h), its vtable's slots that the
  hand-written ones call callbacks of their arguments, of the map global,
  its grid and a mode's range shown or not, the range small and around a
  tile on the map or off it;
- art-renderer: the renderer of map-renderer whose art is read anew (slot
  72): the picture that pcx_read's stub gives (hall_of_fame.HOF_IMAGE) a
  jgl surface whose pixels are the fog's own (so that copying the exe's
  fog over them changes nothing) and whose width and height are a few
  cells of the resources' or none, and the old cells' arrays none or an
  object whose deleting destructor is a callback;
- map-surface: a surface (pcx.h) whose jgl surface's slots that the
  drawing calls (the clip's reset and copy, the tint) are callbacks, or
  that has none now and then;
- map-layers: the layers of a tile to draw (slot 19's), those real games
  draw (LAYERS);
- view-x, view-y: a tile of the map-world to draw, as the renderer's slots
  are called with wrapped places on the map: mostly any, else on an edge;
  around-x and around-y, the tile that slot 21 draws around, the same or
  -1 for none, as the screen's drawing asks;
- screen-rect: a rectangle of the screen whose tiles slot 21 draws (a
  window's or a box's, left, top, right, bottom in 1024 by 768), or none;
- city-hud: the main screen of the cities' boxes (map_view.cpp's
  main_screen_draw_city_hud) in a city-world (city_queries.py), which it
  needs before it: its player one of the world's cities' owners mostly,
  its fonts, the tiles it shows around the world's map; the world's
  cities named, their food, growth, governor and size small, and the
  game's preferences and debug bits those the boxes test;
- animator: the animator (animator.h) of the main screen global, with a
  few timers, animations on the map-world's tiles and map messages, its
  flags of what to draw, the frame's clock and the screen's middle tile
  where it last drew the map or elsewhere.
"""

from __future__ import annotations

import random
import struct

from . import city_queries, city_screen, city_turn, world
from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"map-view": 2, "map-renderer": 3, "art-renderer": 3, "map-surface": 2, "map-layers": 5, "view-x": 3, "view-y": 3, "around-x": 4, "around-y": 4,
         "city-hud": 3, "animator": 3, "screen-rect": 3}
ORDER = ["map-view", "map-renderer", "art-renderer", "map-surface", "map-layers", "view-x", "view-y", "around-x", "around-y", "city-hud", "animator", "screen-rect"]

# The renderer's slots (map_renderer.h's MapRenderer::Slot) and the
# callbacks of their arguments.
RENDERER_SLOTS = {0x18: 6, 0x1C: 6, 0x20: 5, 0x24: 6, 0x28: 6, 0x2C: 6, 0x30: 6, 0x34: 6, 0x38: 6, 0x3C: 6,
                  0x40: 6, 0x44: 5, 0x48: 5, 0x4C: 8, 0x54: 8, 0x60: 7, 0x6C: 4, 0x70: 6, 0x74: 6, 0x78: 6,
                  0x8C: 5, 0x90: 5, 0x94: 6, 0x98: 5, 0x9C: 5, 0xA0: 5, 0xA8: 6, 0xAC: 5, 0xB0: 5, 0xB4: 5,
                  0xBC: 4, 0xCC: 5, 0xD8: 6, 0xE0: 6, 0xE8: 4, 0x104: 6, 0x11C: 3}
RENDERER_SIZE = 0x3EB4
RENDERER_GRID, RENDERER_RANGE_SHOWN, RENDERER_GRID_COLOR, RENDERER_RANGE_COLOR = 0x2B8, 0x2BC, 0x2C0, 0x2C8
RENDERER_RANGE, RENDERER_FLAGS, RENDERER_MAP = 0x2D0, 0x2DC, 0x2E0
# The resources' cells and their shadows', arrays of sprites (slot 72).
RENDERER_CELLS = 0x3EAC
# The map's vtable: its zoom and its lookups of a tile (territory.py's).
MAP_ZOOMED, MAP_TILE_XY, MAP_TILE_UNCHECKED, MAP_SLOTS = 0x28, 0x30, 0x34, 0x38 // 4
# A surface, whole (pcx.h's Surface, whose text style the boxes set at
# 0x6c to 0x9c), and the slots of its jgl surface that the drawing calls.
SURFACE_SIZE, JGL_RESET_CLIP, JGL_GET_CLIP, JGL_TINT = 0x2B8, 0xC4, 0xC8, 0x48
# The main screen (ui.py's), its surface, player, tiles shown, middle tile
# and fonts.
SCREEN_SURFACE, SCREEN_PLAYER, SCREEN_TILES, SCREEN_CENTER, SCREEN_FONTS = 0x274, 0x4DBC, 0x4E70, 0x4E98, 0x4EB0
# A city's (city.h) name, food, governor, yields, size and order.
CITY_NAME, CITY_FOOD, CITY_GOVERNOR, CITY_SURPLUS, CITY_SIZE, CITY_ORDER = 0x1E0, 0x40, 0x34, 0x250, 0x138, 0x4C
PLAYER_ESPIONAGE_2 = 0x1884
# The game's preferences and debug bits.
GAME_PREFERENCES, GAME_DEBUG_BITS, GAME_DIFFICULTY = 0x20, 0x28, 0x2C
# The animator (animator.h) and an animation's fields that it reads.
ANIMATOR_SIZE = 0x1AF0
ANIMATION_SIZE, ANIMATION_X, ANIMATION_Y, ANIMATION_KIND, ANIMATION_SHOWN, ANIMATION_EXTRA = \
    0x190, 0x10, 0x14, 0x24, 0xE4, 0x184
MESSAGE_SIZE = 0x170

GUESTS = {"map-view": (("map_zoom", None),),
          "map-renderer": tuple((f"thiscall{n}", None) for n in sorted(set(RENDERER_SLOTS.values()))),
          "art-renderer": tuple((f"thiscall{n}", None) for n in sorted(set(RENDERER_SLOTS.values()) | {1}))
                          + (("art_pixels", None), ("art_size", None)),
          "map-surface": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("drawing_get_clip", None)),
          # And the city world's that it makes (city_queries.GUESTS).
          "city-hud": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("hash_key_index", None), ("drawing_get_clip", None)),
          "animator": (("thiscall3", None),)}


def d(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def place(lay, st, data) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def table(lay, st, slots: dict[int, int]) -> int:
    """A vtable of those words at those offsets, the driver's random words
    elsewhere."""
    data = Sparse(max(slots) + 4)
    for at, v in slots.items():
        data[at:at + 4] = d(v)
    return place(lay, st, data)


def world_map(ctx: dict, base: str) -> dict:
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError(f"a {base} needs a map-world for its map")
    return m


def map_view(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
             ctx: dict) -> int:
    from . import gen_overrides
    world_map(ctx, "map-view")
    words = {4 * k: rng.getrandbits(32) for k in range(MAP_SLOTS)}
    words[MAP_ZOOMED] = guests["map_zoom"]
    st.write(gen_overrides.MAP_ZOOMED, d(places["map_zoomed"]))
    words[MAP_TILE_XY] = guests["copy:map_tile_xy"]
    words[MAP_TILE_UNCHECKED] = guests["copy:map_tile_unchecked"]
    ctx.setdefault("map-words", {})[0] = table(lay, st, words)
    return edge if edge is not None else rng.randrange(2)


def renderer(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
             ctx: dict, at: int | None = None) -> int:
    m = world_map(ctx, "map-renderer")
    if ctx.get("function") == "map_renderer_draw_terrain":
        from . import gen_overrides
        # Generated maps can draw polar icecaps (map.h's flag 4), on their
        # first and last two rows when they do not wrap north to south.
        m["flags"] |= 4
        ctx.setdefault("map-words", {})[gen_overrides.MAP_WRAP // 4] = m["flags"]
    vtable = table(lay, st, {at: guests[f"thiscall{n}"] for at, n in RENDERER_SLOTS.items()})
    data = Sparse(RENDERER_SIZE)
    data[0:4] = d(vtable)
    e = edge if edge is not None else rng.choices(range(3), (6, 3, 1))[0]
    grid, shown = [(1, 1), (0, 0), (1, 0)][e] if edge is not None else (rng.randrange(2), rng.randrange(2))
    rx = rng.randrange(-1, m["width"] + 1) if e != 2 else rng.getrandbits(32)
    ry = rng.randrange(-1, m["height"] + 1) if e != 2 else rng.getrandbits(32)
    data.pack_into("<ii", RENDERER_GRID, grid, shown)
    # The grid's and the range's colours as the renderer's init sets them
    # (0x00604320), each with its 1 after it, by whether jgl is RGB565.
    rgb565 = rng.randrange(2)
    data.pack_into("<IIII", RENDERER_GRID_COLOR, 0x8000630C if rgb565 else 0x8000318C, 1,
                   0x8000F800 if rgb565 else 0x80007C00, 1)
    data.pack_into("<IIIII", RENDERER_RANGE, rng.choice((0, 1, 2, 3, M32)), rx & M32, ry & M32,
                     rng.getrandbits(32), places["map"])
    if at is not None:
        st.write(at, data)
        return at
    return place(lay, st, data)


def jgl_surface(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int]) -> int:
    """A jgl surface of the slots that the drawing calls, or none now and
    then."""
    if not ((edge == 0) if edge is not None else rng.random() < 0.9):
        return 0
    clip = place(lay, st, struct.pack("<iiii", 0, 0, 1024, 768))
    vtable = table(lay, st, {JGL_RESET_CLIP: guests["thiscall0"], JGL_GET_CLIP: guests["drawing_get_clip"],
                             JGL_TINT: guests["thiscall3"]})
    return place(lay, st, d(vtable) + d(0) + d(clip) + bytes(0x34))


def art_renderer(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
                 ctx: dict) -> int:
    from . import gen_overrides, hall_of_fame
    # The game's renderer, a global object (map_grid_object) larger than the
    # data region, whose sprites its art's load cuts at offsets up to
    # 0x21000 (map_renderer.cpp's runs).
    a = renderer(rng, lay, st, edge, guests, places, ctx, at=places["map_grid_object"])
    # Its pictures are the game's, which it reads unchecked (a failed read
    # leaves no picture to copy into): read as they are.
    ctx["pcx-reads-hold"] = True
    # The load cuts the resources' sprites into the arrays it allocates
    # unchecked (map_renderer_load_images), as the game's code would only
    # with memory run out: its allocations hold.
    ctx["allocations-hold"] = True
    image = table(lay, st, {0x10: guests["art_pixels"], 0xD8: guests["art_size"], 0xDC: guests["art_size"]})
    st.write(hall_of_fame.HOF_IMAGE, d(place(lay, st, d(image) + bytes(0x3C))))
    st.write(gen_overrides.ART_PIXELS, d(places["fog_pixels"]))
    st.write(gen_overrides.ART_SIZE, d(rng.choice((0, 49, 50, 100, 160))))
    old = table(lay, st, {0: guests["thiscall1"]})
    for at in (RENDERER_CELLS, RENDERER_CELLS + 4):
        st.write(a + at, d(0 if rng.random() < 0.5 else place(lay, st, d(old))))
    return a


def surface(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int]) -> int:
    data = Sparse(SURFACE_SIZE)
    data[4:8] = d(jgl_surface(rng, lay, st, edge, guests))
    return place(lay, st, data)


# The layers that real games draw (docs/re/interface.md, slot 19's bits):
# the rivers' 2 or 4 (slot 15's, by what blocks them), 9, the units' 0x100,
# and the info dialog's tile, 0x1fef0 (0x005f461b), which between them set
# and clear each layer's bit.
LAYERS = (2, 4, 9, 0x100, 0x1FEF0)


def layers(rng: random.Random, edge: int | None) -> int:
    return LAYERS[edge] if edge is not None else rng.choice(LAYERS)


def city_hud(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
             ctx: dict) -> int:
    q = ctx.get("city-query")
    if q is None:
        raise RuntimeError("a city-hud needs a city-world before it")
    m = world_map(ctx, "city-hud")
    w, h = m["width"], m["height"]
    a = lay.place(0x5000, 0)
    e = edge if edge is not None else rng.choices(range(3), (6, 2, 1))[0]
    player = rng.choice(q["city_owners"]) if e == 0 else [0, rng.randrange(4), 31][e]
    st.write(a + SCREEN_PLAYER, d(player))
    # Its own surface, which the boxes draw on without one.
    st.write(a + SCREEN_SURFACE + 4, d(jgl_surface(rng, lay, st, None, guests)))
    st.write(a + SCREEN_TILES, b"".join(d(v) for v in (rng.randrange(-2, 2), rng.randrange(w), rng.randrange(-2, 2),
                                                       rng.randrange(h))))
    st.write(a + SCREEN_CENTER, d(rng.randrange(-4, 2 * w + 4)) + d(rng.randrange(-4, 2 * h + 4)))
    # Its fonts, as font_get's stub gives one: its 4 itself, its 8 a size.
    fonts = []
    for _ in range(2):
        f = lay.place(0x10, 0)
        st.write(f + 4, d(f) + d(10))
        fonts.append(f)
    st.write(a + SCREEN_FONTS, d(fonts[0]) + d(rng.getrandbits(32)) + d(fonts[1]))
    # The names of the records a city's order is of, which its box appends
    # to its text: a BLDG's at 0x44 and a PRTO's at 8, of their 32 bytes.
    for at, size, off, n in ((q["buildings_at"], city_queries.BUILDING_SIZE, 0x44, q["n"]),
                             (q["types_at"], city_queries.TYPE_SIZE, 8, q["types"])):
        for i in range(n):
            st.write(at + size * i + off, rng.choice((b"", b"Granary", b"x" * 31)) + b"\0")
    for k, city in enumerate(q["cities"]):
        name = rng.choice((b"", b"Rome", b"A city of a long name", b"x" * 23))
        st.write(city + CITY_NAME, name + b"\0")
        # Its governor's settings, bits 0 to 6 (docs/re/cities.md, governor).
        st.write(city + CITY_GOVERNOR, d(rng.choice((0, 1, 0x10, 0x11, rng.getrandbits(7)))))
        st.write(city + CITY_FOOD, d(rng.choice((0, 3, 10, 40, -1))))
        st.write(city + CITY_SURPLUS, d(rng.choice((0, 1, 2, 5, -1, -3))))
        st.write(city + CITY_SIZE, d(rng.choice((1, 3, 7, 12, 25))))
        # Its shields toward an improvement beyond its order's (city.h,
        # 0x3b8), which the turns to build an improvement add.
        st.write(city + 0x3B8, d(rng.choice((0, 0, 0, 10, 24, 48))))
        # Its order, whose name the box shows: of a record the world has, an
        # improvement (1) only where it has buildings, else a unit (2) or
        # none (0), as city_screen's.
        kind = rng.choice(tuple(t for t in (0, 1, 2, 2) if t != 1 or q["n"]))
        st.write(city + CITY_ORDER, d(rng.randrange(q["n"]) if kind == 1 else
                                      rng.randrange(q["types"]) if kind == 2 else 0) + d(kind))
        # Its citizens, whose specialists' shields the turns to build add.
        st.write(city + city_turn.CITY_CITIZENS, city_turn.citizens(rng, lay, st, 6, city))
    st.write(places["scenario_citizens"], d(place(lay, st, city_turn.records(
        rng, city_turn.CTZNS, city_turn.CTZN_SIZE, ((city_turn.CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2))),)))))
    # The players' second espionage (player.h's espionage[1]), whose slot
    # 0x14 says whether the screen's player's city shows its icon.
    for k in range(city_queries.PLAYERS):
        st.write(places["players"] + city_queries.PLAYER_SIZE * k + PLAYER_ESPIONAGE_2,
                 d(table(lay, st, {0x14: guests["thiscall0"]})))
    game = places["game"]
    st.write(game + GAME_PREFERENCES, d(world.preferences(rng)))
    st.write(game + GAME_DEBUG_BITS, d(rng.choice((0, 4, 8, 0xC))))
    st.write(game + GAME_DIFFICULTY, d(rng.randrange(3)))
    difficulties = Sparse(0x7C * 3)
    for k in range(3):
        difficulties[0x7C * k + 0x68:0x7C * k + 0x6C] = d(rng.choice((10, 12, 20, 4, 1)))
    st.write(places["scenario_difficulties"], d(place(lay, st, difficulties)))
    return a


def animator(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], places: dict[str, int],
             ctx: dict) -> int:
    m = world_map(ctx, "animator")
    e = edge if edge is not None else rng.choices(range(3), (6, 2, 2))[0]
    data = Sparse(ANIMATOR_SIZE)
    data.pack_into("<q", 0, rng.choice((0, 1, 1000, 3579545, -1)))
    # The timers: objects whose 0x20 is below 0 when spent, now and then none.
    timers = []
    for _ in range(rng.randrange(5)):
        timer = Sparse(0x24)
        timer.pack_into("<i", 0x20, rng.choice((-1, 0, 5, -100)))
        timers.append(0 if rng.random() < 0.1 else place(lay, st, timer))
    for k, t in enumerate(timers):
        data.pack_into("<I", 8 + 4 * k, t)
    data.pack_into("<i", 0x1008, len(timers))
    data.pack_into("<i", 0x180C, rng.choice((0, 0, 1, -1)))
    # The map's messages, shown or not, of their times.
    messages = []
    for _ in range(rng.randrange(4)):
        msg = Sparse(MESSAGE_SIZE)
        msg[0x25] = rng.randrange(2)
        msg.pack_into("<II", 0x168, rng.getrandbits(32), rng.choice((0, 1000, M32)))
        messages.append(place(lay, st, msg))
    for k, msg in enumerate(messages):
        data.pack_into("<I", 0x1810 + 4 * k, msg)
    data.pack_into("<i", 0x18D8, len(messages))
    # The animations, a vector of pointers: on the map's tiles mostly.
    animations = []
    for _ in range(rng.randrange(4)):
        an = Sparse(ANIMATION_SIZE)
        x = rng.randrange(m["width"]) if rng.random() < 0.9 else rng.randrange(-2, m["width"] + 2)
        y = rng.randrange(m["height"]) if rng.random() < 0.9 else rng.randrange(-2, m["height"] + 2)
        an.pack_into("<ii", ANIMATION_X, x, y)
        an.pack_into("<i", ANIMATION_KIND, rng.choice((0, 1, 1, 3, 6)))
        an.pack_into("<I", ANIMATION_SHOWN, rng.choice((0, 1, 1, 1)))
        an[ANIMATION_EXTRA] = rng.randrange(2)
        animations.append(place(lay, st, an))
    items = place(lay, st, b"".join(d(v) for v in animations) + bytes(4))
    data.pack_into("<III", 0x18E0, items, items + 4 * len(animations), items + 4 * len(animations))
    flags = [(1, 1, 0, 1), (0, 0, 0, 0), (0, 1, 1, 0)][e] if edge is not None else \
        tuple(rng.randrange(2) for _ in range(4))
    data[0x190C:0x1910] = bytes(flags)
    data[0x1918] = rng.choice((0, 1, 1)) if e else 1
    data[0x1919] = rng.choice((0, 0, 1))
    # The middle tile where it last drew the map: mostly the screen's, which
    # the entry's globals set to 0 to 2.
    data.pack_into("<ii", 0x1AD4, rng.randrange(3), rng.randrange(3))
    # The renderer, the main screen's global one: its slot that draws the
    # screen's tiles a callback, and its view's offsets.
    renderer = places["map_grid_object"]
    st.write(renderer, d(table(lay, st, {0x11C: guests["thiscall3"]})))
    st.write(renderer + 0x3E9C, b"".join(d(rng.choice((0, 0x40, 0x200, -0x40))) for _ in range(4)))
    data.pack_into("<q", 0x1AE0, rng.getrandbits(40))
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "screen-rect":
        # None, the whole screen or a box of it.
        e = edge if edge is not None else rng.choices(range(3), (1, 1, 4))[0]
        if e == 0:
            return 0
        left, top = (0, 0) if e == 1 else (rng.randrange(1024), rng.randrange(768))
        right, bottom = (1024, 768) if e == 1 else (rng.randrange(left, 1025), rng.randrange(top, 769))
        return place(lay, st, struct.pack("<iiii", left, top, right, bottom))
    if base == "map-view":
        return map_view(rng, lay, st, edge, guests, places, ctx)
    if base == "map-renderer":
        return renderer(rng, lay, st, edge, guests, places, ctx)
    if base == "art-renderer":
        return art_renderer(rng, lay, st, edge, guests, places, ctx)
    if base == "map-surface":
        return surface(rng, lay, st, edge, guests)
    if base == "map-layers":
        return layers(rng, edge)
    if base in ("view-x", "view-y", "around-x", "around-y"):
        size = world_map(ctx, base)["width" if base.endswith("x") else "height"]
        e = edge if edge is not None else rng.choices(range(4), (8, 1, 1, 6 if base.startswith("around") else 0))[0]
        return [rng.randrange(size), 0, size - 1, M32][e]
    if base == "city-hud":
        return city_hud(rng, lay, st, edge, guests, places, ctx)
    if base == "animator":
        return animator(rng, lay, st, edge, guests, places, ctx)
    raise ValueError(base)
