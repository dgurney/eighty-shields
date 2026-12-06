fn main() {
	println!("cargo:rerun-if-changed=build.rs");
	civ3_spirv::write("overlay.vert.spv", &civ3_spirv::overlay::vertex());
	civ3_spirv::write("overlay.frag.spv", &civ3_spirv::overlay::fragment());
}
