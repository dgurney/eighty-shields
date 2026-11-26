// The memory hash omits the dropped libraries' ranges in areas.toml.
static constexpr rc::MemRange unhashed[] = {
	{0x00b42998, 0x98}, {0x00cc3fd8, 0x8518}, {0x00ccf768, 4}
};

const rc::ModuleDesc civ3_module = {
	"Civ3Conquests.exe", "31c147c03035714c28e3512e5b71cfc6",
	3417464, 0x2e34092f60565b0full, 0x00400000, 0x008d4000, 0x0064c9f0,
	functions, std::size(functions), imports, bound, std::size(imports),
	nullptr, 0, unhashed, std::size(unhashed)
};
