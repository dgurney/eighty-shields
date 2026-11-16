//! jgl.dll's stubs of its C runtime that late.rs has none of: _expand and exit (its operator
//! new, operator delete, malloc and free are late.rs's jgl_* stubs).

use crate::answers;
use crate::consts::EXIT;
use crate::guest::*;
use crate::tables::Tables;

pub(crate) fn jgl_stubs(t: &mut Tables) {
    // _expand (0x1004eb20), which only the makes' trim calls (0x1000a143 in 0x10009f50, and
    // in 0x1000aa60), behind the test of 0x10070d94 that no sprite passes
    // (jgl::sprite_flag::trimmed): no state calls it, and one that did would stop at ud2.
    t.stub(0x1004eb20, "jgl_expand");
    t.game("jgl_expand", g(2, l(&["ud2", "ret"])).game()
        .returns(answers::one_of(&[0], "nothing: only a trimmed sprite's make calls it, and none is trimmed")));
    // exit (0x1004df00, crt_exit on the platform), which only a surface's failed create
    // reaches: it never returns, so the code after its calls never runs.
    t.stub(0x1004df00, "jgl_exit");
    t.game("jgl_exit", g(1, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"]))
        .returns(answers::one_of(&[0], "nothing: exit does not return")));
}
