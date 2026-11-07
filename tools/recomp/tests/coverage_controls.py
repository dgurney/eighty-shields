"""coverage.EXCEPTIONS of the engine's controls (0x0060a0f0 to 0x00626000,
issue #275) whose callers bound an argument: the paths of the values that
none of them passes."""

from .coverage import Unreachable

EXCEPTIONS: dict[str, Unreachable] = {
    "list_part_set_allocation": Unreachable(
        (0x0060C67C, 0x0060C68F, 0x0060C69B, 0x0060C6AB, 0x0060C6B4, 0x0060C6CC, 0x0060C6D9, 0x0060C6E6,
         0x0060C6F5, 0x0060C703, 0x0060C707, 0x0060C710),
        ("its calls pass 0 bytes: 0x00621cb5 pushes 0, and popup_choices_set_allocation (0x00619a6b to "
         "0x00619ad2) and choice_grid_prepare (0x006149fc) pass on their own argument, which their one call each "
         "passes from popup_clear_choices' bytes (0x006106db, 0x00619ab4), 0 from every caller "
         "(civ3/ui/popup_reset.cpp); so an arena of its own is never made")),
    "popup_choices_set_kind": Unreachable(
        (0x0061932C, 0x00619370),
        ("its one call (0x00611bef in popup_show) passes the popup's kind (+0x166c, 0x00611bc5), which "
         "popup_clear_choices and the script's reader set to 1, 2, 4 or 0x10 only (civ3/ui/popup_reset.cpp, "
         "civ3/ui/popup_script.cpp): the picture grid's case (8) and the other kinds' never run")),
    "check_box_set_text": Unreachable(
        (0x0061E13C,),
        ("its five calls push the buffer 0x0073da38, never none, so the refusal of no text never runs")),
    "picker_enable": Unreachable(
        (0x00621CF8,),
        ("its one call (0x0058318d, in 0x00582f80) pushes 0, so the enable's path never runs")),
    "text_field_group_set_label": Unreachable(
        (0x0061FBCE, 0x0061FBDA),
        ("its one call (0x00610f1f in popup_read_script) is made only with a text (civ3/ui/popup_script.cpp, "
         "`if (text)`) and pushes index 0, so the clear of a label for no text never runs")),
}
