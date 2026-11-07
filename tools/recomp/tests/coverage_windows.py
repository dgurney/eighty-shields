"""coverage.EXCEPTIONS of the window manager's functions (issue #296), each
with the call sites that bound it (docs/re/engine-windows.md)."""

from .coverage import Unreachable

EXCEPTIONS: dict[str, Unreachable] = {
    "window_set_cursor": Unreachable(
        (0x006044EA,),
        ("all 46 direct callers push a constant 0x7f00, 0x7f01, 0x7f02 or 0x7f89 (IDC_ARROW, IBEAM, WAIT, HAND); "
         "the entry has no data or code-pointer reference, so the refusal of another cursor never runs "
         "(docs/re/engine-windows.md, Small methods)")),
    "window_frame_surface": Unreachable(
        (0x00607B66, 0x00607B6D, 0x00607B78, 0x00607B83, 0x00607B8E),
        ("its only caller, progress_dialog_update at 0x0062cb8c, pushes -1, and the entry has no data or "
         "code-pointer reference, so the switch over 0..3 never runs (docs/re/engine-windows.md, Small methods)")),
    "window_route_key": Unreachable(
        (0x006088C0, 0x006088C5, 0x006088CD, 0x006088D9, 0x006088DE, 0x006088E6, 0x006088F2),
        ("the older network layer's manager at 0x00cccbc8 starts zero and has no store, escaped address or "
         "containing object (docs/re/engine-legacy.md, Earlier network and voice managers), so its key "
         "handlers are never offered the key")),
    "windows_update": Unreachable(
        (0x00607EDF, 0x00607EE8),
        ("ui_defaults+0x18 (0x00cad350) has only loads (0x00607da2, 0x00607e07, 0x00607e83, 0x00607ed5, "
         "0x00607f0a, 0x00609304), no store, address escape or data pointer, so it keeps the loader's zero "
         "(docs/re/engine-windows.md, The window manager)")),
    "windows_append_drawing_order": Unreachable(
        (0x00607DD4, 0x00607DD8, 0x00607E11, 0x00607E24, 0x00607E38, 0x00607E43, 0x00607E8D),
        ("the tests of ui_defaults+0x18 (0x00cad350), which keeps the loader's zero: only loads reference it "
         "(docs/re/engine-windows.md, The window manager)")),
    "windows_redraw": Unreachable(
        (0x00609312, 0x0060931D, 0x00609323, 0x0060932C, 0x00609331, 0x00609372),
        ("the start window and the stop at `from`, behind ui_defaults+0x18 (0x00cad350), which keeps the "
         "loader's zero: only loads reference it (docs/re/engine-windows.md, The window manager)")),
    "engine_start": Unreachable(
        (0x006203C8, 0x006203DA, 0x006203EC, 0x00620432, 0x0062044E, 0x0062045C, 0x00620474, 0x00620487),
        ("its only caller, 0x0056c31a, pushes the constant flags 0x9a87 and nothing takes the entry's address, "
         "so the steps of flags 0x8, 0x10, 0x20, 0x100, 0x400, 0x2000 and 0x4000 never run "
         "(docs/re/engine-legacy.md, Unused engine start options)")),
    "form_clear": Unreachable(
        (0x00602301, 0x00602308, 0x00602314, 0x00602316, 0x0060231D, 0x00602327, 0x00602329),
        ("the debug outline's colour at 0x00cac2ec is loader zero: its only references are the loads at "
         "0x006022f6, 0x00602329 and 0x006023ed, with no store, address escape or data pointer "
         "(docs/re/engine-windows.md, Filling a form)")),
    "window_present": Unreachable(
        (0x0060260A, 0x00602620),
        ("a form presents itself only once made: window_create (0x00602030) fails without the surface's "
         "jgl surface, and without one the original reads the clip at address 0 "
         "(docs/re/engine-windows.md, Redrawing)")),
    "window_draw_background": Unreachable(
        (0x0060824F, 0x0060826F, 0x00608279, 0x00608286, 0x00608292, 0x006082A6, 0x006082A7, 0x006082B8, 0x006082C6, 0x006082CA,
         0x006082D1, 0x006082DB, 0x0060831D, 0x00608321, 0x00608335, 0x00608337, 0x0060833B, 0x0060834B, 0x0060834D,
         0x00608373, 0x00608416, 0x00608422, 0x00608424, 0x0060842B, 0x00608435, 0x00608437, 0x00608457),
        ("a Window's background surface (+0x19c) is only stored by its constructor and reset, which store 0 "
         "(0x00603685, 0x00603aba); the other stores to +0x19c (0x004efb0e, 0x00559a0e) are of other structures, "
         "and nothing takes the field's address (docs/re/engine-windows.md, Drawing a window); and its rectangle is "
         "never null: slot 0x13c's only caller, windows_redraw (0x00609385), forwards its own, which all its "
         "callers pass (0x0060949e, 0x00609b33, 0x00609d7c, engine_sink_paint's &rcPaint at 0x006300e8; "
         "window_redraw_area's none at 0x00609443 never runs)")),
    "window_create_base": Unreachable(
        (0x00603F8E, 0x00604009, 0x00604039, 0x0060424A, 0x0060425C),
        ("its only caller, window_create (0x00602147), makes forms, whose slot 0x120 answers `this` in all 74 "
         "form vtables, so the refusal of a form's flags never runs; and jgl is made by engine_start, whose "
         "only caller (0x0056c31a) passes flag 0x8000, before any window and released only at the shutdown "
         "(docs/re/engine-windows.md, Making a window); the window refreshed with it is always none: "
         "window_create forwards its eighth argument, which every caller passes 0 or a register it cleared "
         "(0x0047b858, 0x0047e6c9, 0x00486734, 0x004971c8, 0x004fd0f8, 0x005230b4, 0x0053ac0d, 0x005574d1, "
         "0x0058c91f, 0x005cf66d) and window_set_rect its sixth, 0 at all its callers")),
    "window_set_rect": Unreachable(
        (0x006021E8,),
        ("all 18 callers pass a rectangle: a local's or a field's address (lea), 0x009b22c0 (0x0049dc4a), or "
         "progress_window_open's (0x0062ca7e), which its one caller makes a local (0x005586de); the entry has "
         "no data or code-pointer reference")),
    "window_redraw_rect": Unreachable(
        (0x006025AC, 0x006025B6, 0x006025C0),
        ("its three callers pass a local's or a field's address (0x004fb299, 0x005579e4, 0x005701a9), and the "
         "entry has no data or code-pointer reference, so the redraw of the whole surface never runs")),
    "window_redraw_area": Unreachable(
        (0x00609441,),
        ("its only caller, form_redraw, passes its local rectangle (0x00602573..0x0060257a), and the entry has "
         "no data or code-pointer reference, so the redraw of the whole screen never runs")),
    "form_blit_rect": Unreachable(
        (0x006026FB, 0x00602738),
        ("its only caller passes a local rectangle (0x0061b42a), and the entry has no data or code-pointer "
         "reference, so the blit of the whole form never runs; a form presents itself only once made, and "
         "window_create (0x00602030) fails without the surface's jgl surface (docs/re/engine-windows.md, "
         "Redrawing)")),
}
