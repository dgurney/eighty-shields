fn main() {
	println!("cargo:rerun-if-changed=build.rs");
	civ3_spirv::write("present.vert.spv", &civ3_spirv::present::vertex());
	civ3_spirv::write("present.frag.spv", &civ3_spirv::present::fragment());
}
