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
    "window_set_state": Unreachable(
        (0x00602301, 0x00602308, 0x00602314, 0x00602316, 0x0060231D, 0x00602327, 0x00602329),
        ("the debug outline's colour at 0x00cac2ec is loader zero: its only references are the loads at "
         "0x006022f6, 0x00602329 and 0x006023ed, with no store, address escape or data pointer "
         "(docs/re/engine-windows.md, Filling a form)")),
    "window_draw_cursor": Unreachable(
        (0x006023F7,),
        ("the debug outline's colour at 0x00cac2ec is loader zero: its only references are loads "
         "(docs/re/engine-windows.md, Filling a form)")),
    "window_present": Unreachable(
        (0x0060260A, 0x00602620),
        ("a form presents itself only once made: window_create (0x00602030) fails without the surface's "
         "jgl surface, and without one the original reads the clip at address 0 "
         "(docs/re/engine-windows.md, Redrawing)")),
    "window_draw_background": Unreachable(
        (0x0060826F, 0x00608279, 0x00608286, 0x00608292, 0x006082A6, 0x006082A7, 0x006082B8, 0x006082C6, 0x006082CA,
         0x006082D1, 0x006082DB, 0x0060831D, 0x00608321, 0x00608335, 0x00608337, 0x0060833B, 0x0060834B, 0x0060834D,
         0x00608373, 0x00608416, 0x00608422, 0x00608424, 0x0060842B, 0x00608435, 0x00608437, 0x00608457),
        ("a Window's background surface (+0x19c) is only stored by its constructor and reset, which store 0 "
         "(0x00603685, 0x00603aba); the other stores to +0x19c (0x004efb0e, 0x00559a0e) are of other structures, "
         "and nothing takes the field's address (docs/re/engine-windows.md, Drawing a window)")),
    "form_draw_to_screen": Unreachable(
        (0x0060286F, 0x006028EB),
        ("ui_defaults+0x14/0x1c/0x20 (0x00cad34c, 0x00cad354, 0x00cad358) have only loads, no store, address "
         "escape or data pointer, so they keep the loader's zero (docs/re/engine-windows.md, Drawing a window)")),
    "window_draw_frame_to_screen": Unreachable(
        (0x00608602,),
        ("ui_defaults+0x14 (0x00cad34c) has only loads, no store, address escape or data pointer "
         "(docs/re/engine-windows.md, Drawing a window)")),
    "window_create_base": Unreachable(
        (0x00603F8E, 0x00604009, 0x00604039),
        ("its only caller, window_create (0x00602147), makes forms, whose slot 0x120 answers `this` in all 74 "
         "form vtables, so the refusal of a form's flags never runs; and jgl is made by engine_start, whose "
         "only caller (0x0056c31a) passes flag 0x8000, before any window and released only at the shutdown "
         "(docs/re/engine-windows.md, Making a window)")),
}
