// Maps recompiled modules into guest memory from the original PE files and
// binds their imports to host implementations.

#include "rc/runtime.h"

#include "rc/coverage.h"

#include <array>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>

namespace rc {

namespace {

std::mutex g_mod_lock;
std::map<std::string, const ModuleDesc*> g_registered; // lower-case file name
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

uint16_t u16(const std::vector<uint8_t>& d, size_t o) { return static_cast<uint16_t>(d.at(o) | (d.at(o + 1) << 8)); }
uint32_t u32(const std::vector<uint8_t>& d, size_t o) { return u16(d, o) | (static_cast<uint32_t>(u16(d, o + 2)) << 16); }

} // namespace

void register_module(const ModuleDesc* desc) {
	std::lock_guard lk(g_mod_lock);
	g_registered[lower(desc->name)] = desc;
	coverage::attach(desc);
}

const ModuleDesc* find_registered_module(std::string_view file_name) {
	std::lock_guard lk(g_mod_lock);
	auto it = g_registered.find(lower(file_name));
	return it == g_registered.end() ? nullptr : it->second;
}

LoadedModule* map_module(const ModuleDesc* desc, const std::filesystem::path& file) {
	std::ifstream in(file, std::ios::binary);
	if (!in) fatal("cannot open %s", file.string().c_str());
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (d.size() != desc->file_size || fnv1a64(d.data(), d.size()) != desc->fnv1a)
		fatal("%s is not the file this build was made from (MD5 %s, %llu bytes). "
		      "Build again with CIV3_DIR set to this install.",
		      file.string().c_str(), desc->md5, static_cast<unsigned long long>(desc->file_size));

	const uint32_t pe = u32(d, 0x3C);
	const uint16_t nsec = u16(d, pe + 6);
	const uint16_t opt_size = u16(d, pe + 20);
	const size_t opt = pe + 24;
	const uint32_t base = u32(d, opt + 28);
	const uint32_t size = u32(d, opt + 56);
	const uint32_t hdr_size = u32(d, opt + 60);
	if (base != desc->base || size != desc->size) fatal("%s: unexpected image layout", desc->name);

	if (vm_reserve(base, size, desc->name) != base) fatal("cannot map %s at %08x", desc->name, base);
	vm_commit(base, size);
	uint8_t* m = mem();
	std::memcpy(m + base, d.data(), std::min<size_t>(hdr_size, d.size()));
	size_t sec = opt + opt_size;
	for (uint16_t i = 0; i < nsec; ++i, sec += 40) {
		const uint32_t vsize = u32(d, sec + 8), va = u32(d, sec + 12);
		const uint32_t raw_size = u32(d, sec + 16), raw_ptr = u32(d, sec + 20);
		const uint32_t n = std::min(raw_size, vsize ? vsize : raw_size);
		if (raw_ptr && n) std::memcpy(m + base + va, d.data() + raw_ptr, std::min<size_t>(n, d.size() - raw_ptr));
	}

	auto mod = std::make_unique<LoadedModule>();
	mod->desc = desc;
	mod->name = desc->name;
	mod->base = base;
	mod->size = size;
	mod->path = file;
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
	RC_INFO("mapped %s at %08x (%u functions, %u imports, %d unimplemented)", desc->name, base,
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
