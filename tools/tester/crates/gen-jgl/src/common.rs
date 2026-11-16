//! What the kinds of jgl.dll's objects share: the objects a state has made, which the list of
//! every jgl object holds (objects.rs), and the image's vtables of the objects' classes, whose
//! slots hold copies of jgl's methods.

use civ3_gen::harness::{image_place, GenError};
use civ3_gen_world::cx::Cx;

/// The live jgl objects a state's kinds made, in the order made: each is in the list of
/// every jgl object, which the base constructor (0x10001310) adds each object to and the base
/// destructor (0x10001350) takes it out of, and which objects.rs makes of them.
#[derive(Default)]
pub struct Live {
    pub objects: Vec<i64>,
}

/// Notes `object` as live: the list holds it.
pub fn live(cx: &mut Cx, object: i64) {
    cx.ctx.get_or_insert_with(Live::default).objects.push(object);
}

/// The live objects noted so far.
pub fn lives(cx: &Cx) -> Vec<i64> {
    cx.ctx.get::<Live>().map_or_else(Vec::new, |l| l.objects.clone())
}

/// A block of `size` bytes that jgl's operator new or malloc gave, at a place of the state.
pub fn block(cx: &mut Cx, size: i64) -> Result<i64, GenError> {
    cx.lay.place(cx.rng, size, 8)
}

/// The image's vtable at the game's `vtable`, its `slots` (byte offset, name) the copies of
/// those functions (registry::CopyRule's, which the kinds' tests copy), so that a virtual call
/// on an object of the class reaches the original's code on both sides, as in the game. The
/// other slots keep the image's addresses, of the game's code, which a call reaches nothing at
/// (a state fails that calls one).
pub fn vtable(cx: &mut Cx, vtable: i64, slots: &[(i64, &str)]) {
    for (offset, name) in slots {
        let copy = cx.guests.get(&format!("copy:{name}")).unwrap_or_else(|| panic!("no copy of {name}, a slot of the vtable {vtable:08x}"));
        cx.st.write32(image_place(vtable + offset), copy.entry());
    }
}
