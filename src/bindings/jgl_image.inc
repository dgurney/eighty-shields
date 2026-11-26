static constexpr rc::ExportDesc exports[] = {
	{"get_graphsy_object_ptr", 0x1003b290}
};

const rc::ModuleDesc jgl_module = {
	"jgl.dll", "6b3734df025f302b987fb906331bae3d",
	499712, 0x6d02ab946a60cb2bull, 0x10000000, 0x0007c000, 0x10050260,
	functions, std::size(functions), imports, bound, std::size(imports),
	exports, std::size(exports), nullptr, 0
};
