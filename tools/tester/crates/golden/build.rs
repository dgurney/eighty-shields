fn main() {
    let slot = "../../../slot";
    println!("cargo:rerun-if-changed={slot}/civ3_slot.c");
    println!("cargo:rerun-if-changed={slot}/civ3_slot.h");
    cc::Build::new()
        .file(format!("{slot}/civ3_slot.c"))
        .define("CIV3_SLOT_LIBRARY", None)
        .compile("civ3_slot");
}
