#include "rc/runtime.h"

#include "rc/coverage.h"

#include <array>
#include <memory>
#include <mutex>

namespace rc {

namespace {

std::mutex g_mod_lock;
std::vector<std::unique_ptr<LoadedModule>> g_loaded;

std::string lower(std::string_view s) {
	std::string r(s);
	for (auto& ch : r)
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
	return r;
}

// Imports with no host implementation get a stub that reports which API was
// called. Stubs are template instances so each knows its own index.
constexpr int kMaxMissing = 1024;
std::array<std::string, kMaxMissing> g_missing_names;
int g_missing_count = 0;

template <int N> void missing_stub(Cpu& c) {
	const uint32_t ret = rd32(c.mem, c.esp);
	RC_ERROR("unimplemented API %s called from %08x", g_missing_names[N].c_str(), ret);
	trap(c, ret, ("unimplemented API " + g_missing_names[N]).c_str());
}

template <int... I> constexpr std::array<HostFn, sizeof...(I)> make_stubs(std::integer_sequence<int, I...>) {
	return {&missing_stub<I>...};
}
const auto g_missing_stubs = make_stubs(std::make_integer_sequence<int, kMaxMissing>{});

HostFn missing_api(const std::string& name) {
	if (g_missing_count >= kMaxMissing) fatal("too many unimplemented imports");
	g_missing_names[g_missing_count] = name;
	return g_missing_stubs[g_missing_count++];
}

} // namespace

LoadedModule* bind_module(const ModuleDesc* desc, InitializeModuleData initialize) {
	coverage::attach(desc);
	const uint32_t base = desc->base, size = desc->size;
	if (vm_reserve(base, size, desc->name) != base) fatal("cannot allocate data for %s", desc->name);
	vm_commit(base, size);
	uint8_t* m = mem();
	initialize(m, base, size);

	auto mod = std::make_unique<LoadedModule>();
	mod->desc = desc;
	mod->name = desc->name;
	mod->base = base;
	mod->size = size;
	for (uint32_t i = 0; i < desc->export_count; ++i) mod->exports.emplace_back(desc->exports[i].name, desc->exports[i].addr);

	for (uint32_t i = 0; i < desc->function_count; ++i) register_function(desc->functions[i].addr, desc->functions[i].fn);

	int missing = 0;
	for (uint32_t i = 0; i < desc->import_count; ++i) {
		const ImportDesc& imp = desc->imports[i];
		HostFn fn = find_api(imp.dll, imp.name);
		const std::string full = std::string(imp.dll) + "!" + imp.name;
		if (!fn) {
			fn = missing_api(full);
			++missing;
			RC_DEBUG("%s: no implementation for %s", desc->name, full.c_str());
		}
		desc->import_table[i] = fn;
		wr32(m, imp.iat, make_thunk(fn, imp.name));
	}
	RC_INFO("bound %s at %08x (%u functions, %u imports, %d unimplemented)", desc->name, base,
	        desc->function_count, desc->import_count, missing);

	std::lock_guard lk(g_mod_lock);
	g_loaded.push_back(std::move(mod));
	return g_loaded.back().get();
}

LoadedModule* add_host_module(std::string_view name, std::initializer_list<std::pair<const char*, HostFn>> exports) {
	auto mod = std::make_unique<LoadedModule>();
	mod->name = std::string(name);
	// Host modules still need a distinct guest "base" to act as an HMODULE.
	mod->base = vm_reserve(0, 0x10000, "host module");
	vm_commit(mod->base, 0x1000, prot_read);
	mod->size = 0x10000;
	for (auto& [ename, fn] : exports) mod->exports.emplace_back(ename, make_thunk(fn, ename));
	mod->initialised = true;
	std::lock_guard lk(g_mod_lock);
	g_loaded.push_back(std::move(mod));
	return g_loaded.back().get();
}

LoadedModule* find_loaded_module(std::string_view name) {
	std::string want = lower(name);
	if (auto slash = want.find_last_of("\\/"); slash != std::string::npos) want = want.substr(slash + 1);
	if (want.find('.') == std::string::npos) want += ".dll";
	std::lock_guard lk(g_mod_lock);
	for (auto& m : g_loaded)
		if (lower(m->name) == want) return m.get();
	return nullptr;
}

LoadedModule* module_by_base(uint32_t base) {
	std::lock_guard lk(g_mod_lock);
	for (auto& m : g_loaded)
		if (m->base == base) return m.get();
	return nullptr;
}

uint32_t module_export(LoadedModule* mod, std::string_view name) {
	for (auto& [n, a] : mod->exports)
		if (n == name) return a;
	return 0;
}

std::vector<LoadedModule*> loaded_modules() {
	std::lock_guard lk(g_mod_lock);
	std::vector<LoadedModule*> r;
	for (auto& m : g_loaded) r.push_back(m.get());
	return r;
}

} // namespace rc
