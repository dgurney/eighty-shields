// Hand-written code (civ3/ and jgl/) is to stop saying how its memory is kept
// (#442): only the backing directory, civ3/include/civ3/guest/, touches guest
// memory, the guest's registers and calling convention, and the guest
// addresses of the game's names, so that the native build (#443) replaces
// that directory rather than every caller. This test holds each other file to
// its count in guest_boundary.baseline: more is a new use of the guest
// machine, and fewer means the same commit lowers the baseline, so each
// area's migration (#446, #447, #448, #450, #455) drives its own files to 0
// and nothing creeps back.
//
// What counts, each occurrence once (comments and strings don't count, but
// the include's path does):
//   include   an #include of an rc/ header
//   rc        a name of the rc:: namespace other than rc::Cpu, which stays
//             until the guest machine is stripped (#445), or `namespace rc`
//   cpu       a member of the guest CPU `c` (c.mem, c.esp, c.eax and the
//             other registers, flags and fs_base)
//   arg       A(i), a stack argument
//   pointer   civ3::ptr and civ3::addr, or ptr(c, ...) and addr(c, ...)
//   copy      guest_copy, guest_fill, guest_strcpy, guest_strcat, copy_str
//             and copy_forward
//   call      the guest ABI's calls: call, call_at, call_method, method_at,
//             call_thiscall, call_virtual (a view's too), virtual_at,
//             call_indirect, call_indirect_at, call_import and import_at
//   address   civ3::globals, civ3::entries and civ3::imports (jgl's too),
//             the guest addresses the recompiler names
//   abi       a definition with the guest ABI, below level `native`:
//             CIV3_CDECL, CIV3_THISCALL, CIV3_STDCALL, CIV3_REGISTERS,
//             CIV3_ENTRY and their JGL_ forms
//   integer   civ3::detail::Backing, the one door between a typed pointer
//             and the 32-bit address that holds it (#481): the views,
//             proxies, gaddr, Code, Vtable and Bytes keep their addresses
//             private, so the compiler refuses every other conversion of a
//             pointer to or from an integer, and this counts the door
// Not checked: the backing directory, the guest-only aids that step 5 deletes
// with the tester (#445) — the shadow check (civ3/state/shadow*), the views'
// unit test with its stand-in names (civ3/test/view_test.cpp, civ3_names.h),
// and the guest runner for rule-logic unit tests (civ3/test/rules/guest_runner.cpp).
// The rule-logic test sources themselves (civ3/test/rules/*_test.cpp, harness.h)
// ARE checked and must stay at 0 so they compile unchanged on the native branch.
//   guest_boundary_test <repository>           check against the baseline
//   guest_boundary_test <repository> --write   lower the baseline to the counts
//   guest_boundary_test --self-test            check the scanner and the baseline

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* baseline_path = "tools/tests/guest_boundary.baseline";

enum Kind { include, rc, cpu, arg, pointer, copy, call, address, abi, integer, kinds };
constexpr std::array<const char*, kinds> kind_names = {"include", "rc",   "cpu", "arg",  "pointer", "copy",
                                                       "call",    "address", "abi", "integer"};

const std::vector<std::string_view> cpu_members = {"mem", "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi",
                                                   "edi", "df", "eflags_extra", "fs_base", "rflags", "fpu",
                                                   "xmm", "thread", "frames"};
const std::vector<std::string_view> copies = {"guest_copy", "guest_fill", "guest_strcpy",
                                              "guest_strcat", "copy_str", "copy_forward"};
const std::vector<std::string_view> calls = {"call", "call_at", "call_method", "method_at",
                                             "call_thiscall", "call_virtual", "virtual_at", "call_indirect",
                                             "call_indirect_at", "call_import", "import_at"};
const std::vector<std::string_view> names = {"globals", "entries", "imports"};
const std::vector<std::string_view> definitions = {
	"CIV3_CDECL", "CIV3_THISCALL", "CIV3_STDCALL", "CIV3_REGISTERS", "CIV3_ENTRY",
	"JGL_CDECL",  "JGL_THISCALL",  "JGL_STDCALL",  "JGL_REGISTERS",
};
// The namespaces whose names of the helpers count: the guest helpers are
// civ3's, which jgl's code reaches as its own too.
const std::vector<std::string_view> ours = {"civ3", "jgl"};

bool word_char(char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; }
bool space(char ch) { return std::isspace(static_cast<unsigned char>(ch)); }

bool contains(const std::vector<std::string_view>& v, std::string_view s) {
	return std::find(v.begin(), v.end(), s) != v.end();
}

// The source with comments, strings and character literals blanked, lines
// kept, so neither counts and positions still give line numbers.
std::string strip(const std::string& s) {
	std::string out = s;
	for (size_t i = 0; i < s.size();) {
		if (s.compare(i, 2, "//") == 0) {
			for (; i < s.size() && s[i] != '\n'; ++i) out[i] = ' ';
		} else if (s.compare(i, 2, "/*") == 0) {
			const size_t end = std::min(s.find("*/", i + 2), s.size() - 2) + 2;
			for (; i < end; ++i)
				if (s[i] != '\n') out[i] = ' ';
		} else if (s[i] == '"' || s[i] == '\'') {
			// A digit separator (0x1'000) is no character literal.
			if (s[i] == '\'' && i > 0 && std::isxdigit(static_cast<unsigned char>(s[i - 1]))) {
				++i;
				continue;
			}
			const char quote = s[i];
			for (++i; i < s.size() && s[i] != quote && s[i] != '\n'; ++i) {
				if (s[i] == '\\') out[i++] = ' ';
				out[i] = ' ';
			}
			++i;
		} else {
			++i;
		}
	}
	return out;
}

struct Found {
	int line;
	Kind kind;
	std::string what;
};

class Scanner {
public:
	explicit Scanner(const std::string& source) : raw(source), s(strip(source)) {}

	std::vector<Found> scan() const {
		std::vector<Found> out;
		includes(out);
		for (size_t i = 0; i < s.size(); ++i) {
			if (!word_char(s[i]) || (i > 0 && word_char(s[i - 1])) || std::isdigit(static_cast<unsigned char>(s[i])))
				continue;
			size_t e = i;
			while (e < s.size() && word_char(s[e])) ++e;
			const std::string_view word(s.data() + i, e - i);
			word_at(i, e, word, out);
			i = e - 1;
		}
		std::sort(out.begin(), out.end(), [](const Found& a, const Found& b) { return a.line < b.line; });
		return out;
	}

private:
	std::string raw, s;

	int line_of(size_t at) const {
		return 1 + static_cast<int>(std::count(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(at), '\n'));
	}

	size_t skip_space(size_t p) const {
		while (p < s.size() && space(s[p])) ++p;
		return p;
	}

	// What qualifies the word at `at`: "." or "->" for a member, the
	// namespace before "::", or "" for none.
	std::string_view qualifier(size_t at) const {
		size_t b = at;
		while (b > 0 && space(s[b - 1])) --b;
		if (b > 0 && s[b - 1] == '.') return ".";
		if (b > 1 && s[b - 1] == '>' && s[b - 2] == '-') return "->";
		if (b > 1 && s[b - 1] == ':' && s[b - 2] == ':') {
			size_t q = b - 2;
			while (q > 0 && space(s[q - 1])) --q;
			const size_t end = q;
			while (q > 0 && word_char(s[q - 1])) --q;
			return q == end ? std::string_view("::") : std::string_view(s.data() + q, end - q);
		}
		return {};
	}

	// The word before the one at `at`, if only spaces part them.
	std::string_view previous_word(size_t at) const {
		size_t b = at;
		while (b > 0 && space(s[b - 1])) --b;
		const size_t end = b;
		while (b > 0 && word_char(s[b - 1])) --b;
		return std::string_view(s.data() + b, end - b);
	}

	// Whether a call's parenthesis follows `e`, past a template's arguments,
	// and where it is.
	bool call_follows(size_t e, size_t& paren) const {
		size_t p = skip_space(e);
		if (p < s.size() && s[p] == '<') {
			const size_t close = s.find_first_of(">;(){}", p);
			if (close == std::string::npos || s[close] != '>') return false;
			p = skip_space(close + 1);
		}
		paren = p;
		return p < s.size() && s[p] == '(';
	}

	bool scope_follows(size_t e) const {
		const size_t p = skip_space(e);
		return p + 1 < s.size() && s[p] == ':' && s[p + 1] == ':';
	}

	// The name after "::" at `e`.
	std::string_view scoped_name(size_t e) const {
		size_t p = skip_space(skip_space(e) + 2);
		const size_t b = p;
		while (p < s.size() && word_char(s[p])) ++p;
		return std::string_view(s.data() + b, p - b);
	}

	// Whether the first argument of the call at `paren` is `c` alone.
	bool cpu_first(size_t paren) const {
		const size_t p = skip_space(paren + 1);
		if (p >= s.size() || s[p] != 'c' || (p + 1 < s.size() && word_char(s[p + 1]))) return false;
		const size_t q = skip_space(p + 1);
		return q < s.size() && (s[q] == ',' || s[q] == ')');
	}

	void put(std::vector<Found>& out, size_t at, Kind kind, std::string what) const {
		out.push_back({line_of(at), kind, std::move(what)});
	}

	void includes(std::vector<Found>& out) const {
		std::istringstream in(raw);
		std::string line;
		for (int n = 1; std::getline(in, line); ++n) {
			std::string_view l = line;
			const size_t hash = l.find_first_not_of(" \t");
			if (hash == std::string_view::npos || l[hash] != '#') continue;
			l.remove_prefix(hash + 1);
			l.remove_prefix(std::min(l.find_first_not_of(" \t"), l.size()));
			if (!l.starts_with("include")) continue;
			l.remove_prefix(7);
			l.remove_prefix(std::min(l.find_first_not_of(" \t"), l.size()));
			if (l.starts_with("\"rc/") || l.starts_with("<rc/"))
				out.push_back({n, include, std::string(l.substr(0, l.find_first_of(" \t/", 4)))});
		}
	}

	void word_at(size_t i, size_t e, std::string_view word, std::vector<Found>& out) const {
		const std::string_view q = qualifier(i);
		const bool member = q == "." || q == "->";
		const bool unqualified_or_ours = q.empty() || contains(ours, q);
		size_t paren = 0;
		if (word == "Backing" && !member && (q.empty() || q == "detail")) {
			put(out, i, integer, "detail::Backing");
		} else if (word == "rc" && !member && (q.empty() || q == "::")) {
			if (scope_follows(e)) {
				const std::string_view n = scoped_name(e);
				if (n != "Cpu") put(out, i, rc, "rc::" + std::string(n));
			} else if (previous_word(i) == "namespace") {
				put(out, i, rc, "namespace rc");
			}
		} else if (word == "c" && q.empty()) {
			const size_t p = skip_space(e);
			if (p < s.size() && s[p] == '.') {
				size_t b = skip_space(p + 1), m = b;
				while (m < s.size() && word_char(s[m])) ++m;
				const std::string_view n(s.data() + b, m - b);
				if (contains(cpu_members, n)) put(out, i, cpu, "c." + std::string(n));
			}
		} else if (word == "A" && q.empty() && call_follows(e, paren) && previous_word(i) != "define") {
			put(out, i, arg, "A()");
		} else if ((word == "ptr" || word == "addr") && call_follows(e, paren) &&
		           (contains(ours, q) || (q.empty() && cpu_first(paren)))) {
			put(out, i, pointer, std::string(word));
		} else if (contains(copies, word) && unqualified_or_ours && call_follows(e, paren)) {
			put(out, i, copy, std::string(word));
		} else if (contains(calls, word) && (unqualified_or_ours || (member && word == "call_virtual")) &&
		           call_follows(e, paren) && previous_word(i) != "define") {
			put(out, i, call, std::string(word));
		} else if (contains(names, word) && !member && (contains(ours, q) || (q.empty() && scope_follows(e)))) {
			put(out, i, address, std::string(word) + "::");
		} else if (contains(definitions, word) && q.empty() && call_follows(e, paren) && previous_word(i) != "define") {
			put(out, i, abi, std::string(word));
		}
	}
};

bool checked(const std::string& rel) {
	return !rel.starts_with("civ3/include/civ3/guest/") && !rel.starts_with("civ3/state/shadow") &&
	       rel != "civ3/test/view_test.cpp" && rel != "civ3/test/civ3_names.h" &&
	       rel != "civ3/test/rules/guest_runner.cpp";
}

std::map<std::string, std::vector<Found>> scan_tree(const fs::path& root) {
	std::map<std::string, std::vector<Found>> out;
	for (const char* dir : {"civ3", "jgl"}) {
		if (!fs::exists(root / dir)) continue;
		for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
			const fs::path& p = e.path();
			const std::string rel = fs::relative(p, root).generic_string();
			if (!e.is_regular_file() || (p.extension() != ".cpp" && p.extension() != ".h") || !checked(rel)) continue;
			std::ifstream in(p, std::ios::binary);
			std::stringstream text;
			text << in.rdbuf();
			out[rel] = Scanner(text.str()).scan();
		}
	}
	return out;
}

std::map<std::string, int> read_baseline(const fs::path& file) {
	std::map<std::string, int> out;
	std::ifstream in(file);
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream fields(line);
		std::string path;
		int n = 0;
		if (line.empty() || line[0] == '#' || !(fields >> path >> n)) continue;
		out[path] = n;
	}
	return out;
}

std::string by_kind(const std::vector<Found>& list) {
	std::array<int, kinds> n{};
	for (const Found& f : list) ++n[f.kind];
	std::string out;
	for (int k = 0; k < kinds; ++k)
		if (n[k]) out += (out.empty() ? "" : ", ") + std::to_string(n[k]) + " " + kind_names[k];
	return out;
}

// Checks the tree against its baseline, or with `write` lowers the baseline.
int run(const fs::path& root, bool write, std::ostream& out, std::ostream& err) {
	const auto found = scan_tree(root);
	if (found.empty()) {
		err << "guest_boundary: no sources under " << root << "\n";
		return 2;
	}
	const fs::path baseline_file = root / baseline_path;
	const auto baseline = read_baseline(baseline_file);
	int rose = 0, fell = 0, total = 0, files = 0;
	std::vector<Found> all;
	for (const auto& [rel, list] : found) {
		const int n = static_cast<int>(list.size());
		const auto it = baseline.find(rel);
		const int allowed = it == baseline.end() ? 0 : it->second;
		total += n;
		files += n > 0;
		all.insert(all.end(), list.begin(), list.end());
		if (n > allowed) {
			++rose;
			err << rel << ": " << n << " uses of the guest machine (" << by_kind(list) << "), the baseline allows "
			    << allowed << ": use the backing's interfaces (civ3/include/civ3/guest/)\n";
			for (const Found& f : list) err << "  " << rel << ":" << f.line << ": " << kind_names[f.kind] << " " << f.what << "\n";
		} else if (n < allowed) {
			++fell;
			if (!write)
				err << rel << ": " << n << " uses of the guest machine, down from " << allowed << ": lower "
				    << baseline_path << " (guest_boundary_test <repository> --write)\n";
		}
	}
	for (const auto& [rel, allowed] : baseline)
		if (!found.contains(rel)) {
			++fell;
			if (!write) err << rel << ": in " << baseline_path << " but not a checked source: remove its line\n";
		}
	if (write) {
		if (rose) {
			err << "guest_boundary: not written: --write only lowers the baseline; raising a file's line is a hand edit\n";
			return 1;
		}
		std::ofstream o(baseline_file, std::ios::binary);
		o << "# Uses of the guest machine in each file of hand-written code outside the backing\n"
		  << "# directory (civ3/include/civ3/guest/), which tools/tests/guest_boundary.cpp holds\n"
		  << "# them to. Lower a line as an area leaves guest memory (guest_boundary_test\n"
		  << "# <repository> --write); never raise one.\n";
		for (const auto& [rel, list] : found)
			if (!list.empty()) o << rel << " " << list.size() << "\n";
		out << "guest_boundary: wrote " << baseline_path << ", " << total << " uses in " << files << " files\n";
		return 0;
	}
	if (rose || fell) return 1;
	out << "guest_boundary: " << total << " uses of the guest machine in " << files << " files, as the baseline ("
	    << by_kind(all) << ")\n";
	return 0;
}

int self_test() {
	int failed = 0;
	const auto expect = [&](const char* what, bool ok) {
		if (!ok) {
			std::cerr << "self-test failed: " << what << "\n";
			++failed;
		}
	};
	const auto count = [](const std::string& src) { return Scanner(src).scan().size(); };
	const auto kind = [](const std::string& src) {
		const auto f = Scanner(src).scan();
		return f.size() == 1 ? f[0].kind : kinds;
	};

	expect("an rc/ include", kind("#include \"rc/guest.h\"\n") == include);
	expect("an rc/ include with spaces", kind("  #  include <rc/log.h>\n") == include);
	expect("another include", count("#include \"civ3/guest/view.h\"\n#include \"rcx/a.h\"\n") == 0);
	expect("rc:: names", count("rc::rd32(c.mem, a); ::rc::trap(c, 0, \"\");") == 3);
	expect("rc::Cpu stays", count("void f(rc::Cpu& c); void g(::rc::Cpu & c);") == 0);
	expect("using namespace rc", kind("using namespace rc;") == rc);
	expect("another namespace's rc", count("x::rc::y; a.rc; b->rc::z;") == 0);
	expect("the CPU's members", count("c.mem; c.esp; c . ecx; c.fs_base;") == 4);
	expect("another c's", count("x.c.mem; c.citizens; cc.mem;") == 0);
	expect("A(i)", kind("const uint32_t x = A(2);") == arg);
	expect("A's definition and other A's", count("#define A(i) x\nB::A(1); v.A(1); AA(1);") == 0);
	expect("civ3::ptr and addr", count("civ3::ptr<char>(c, a); civ3::addr(c, p); ptr(c, a); addr(c, p);") == 4);
	expect("other ptr and addr", count("t.ptr(); ptr(); addr(x); v.addr; std::addr(c);") == 0);
	expect("the copies", count("guest_copy(c, a, b, 4); civ3::copy_str(c, a, b); copy_forward(c, a, b, n);") == 3);
	expect("the calls", count("call(c, f); civ3::call_at(c, 8, f); method_at(c, 8, f, s); virtual_at(c, 8, s, 4);"
	                          "call_indirect(c, t); jgl::call_virtual(c, s, 4);") == 6);
	expect("a view's call_virtual", kind("g.plague().call_virtual(c, DataIO::record_size);") == call);
	expect("other calls", count("s.call(c); p->call_at(1); std::call(1); call; recall(c); call_me(c);") == 0);
	expect("the guest names", count("civ3::globals::map; globals::x; entries::f; jgl::imports::y;") == 4);
	expect("a using of the names", kind("using namespace civ3::globals;") == address);
	expect("other names", count("platform::globals::x; s.globals; globals; my_globals::x;") == 0);
	expect("the guest ABI's definitions", count("CIV3_CDECL(rand) {}\nCIV3_THISCALL(f, 1) {}\nJGL_REGISTERS(g) {}") == 3);
	expect("native definitions", count("CIV3_ADAPTER(map_tile, civ3::map::tile);\nCIV3_NATIVE(cdecl, f, g);") == 0);
	expect("comments and strings", count("// c.mem rc::rd32 A(1)\n/* call(c, f) */ s = \"globals::x c.esp\";") == 0);
	expect("a digit separator", count("x = 0x1'000; y = c.mem;") == 1);
	expect("lines", Scanner("\n\nx = c.eax;").scan()[0].line == 3);
	expect("the integer door", count("civ3::detail::Backing::addr(p); detail::Backing::word<gaddr<void>>(a); Backing x;") == 3);
	expect("another Backing", count("s.Backing; other::Backing::x; BackingStore y;") == 0);

	// The baseline, in a tree of its own.
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const fs::path root = fs::temp_directory_path() / ("guest_boundary_self_test_" + std::to_string(stamp));
	fs::remove_all(root);
	for (const char* d : {"civ3/ui", "civ3/state", "civ3/test/rules", "civ3/include/civ3/guest", "jgl", "tools/tests"})
		fs::create_directories(root / d);
	const auto put = [&](const char* rel, const std::string& text) {
		std::ofstream(root / rel, std::ios::binary) << text;
	};
	const std::string one = "void f(rc::Cpu& c) { c.eax = 1; }\n";
	const std::string two = one + "void g(rc::Cpu& c) { rc::wr8(c.mem, 0, 1); }\n";
	put("civ3/ui/form.cpp", one);
	put("jgl/surface.cpp", "");
	for (const char* rel : {"civ3/state/shadow.cpp", "civ3/state/shadow_known.h", "civ3/test/view_test.cpp",
	                        "civ3/test/rules/guest_runner.cpp", "civ3/include/civ3/guest/view.h"})
		put(rel, two);
	put("civ3/test/rules/combat_test.cpp", "void ok() {}\n");
	put(baseline_path, "civ3/ui/form.cpp 1\n");
	std::ostringstream sink;
	expect("the tree as its baseline", run(root, false, sink, sink) == 0);
	put("civ3/test/rules/combat_test.cpp", one);
	expect("guest use in a rule test fails", run(root, false, sink, sink) == 1);
	put("civ3/test/rules/combat_test.cpp", "void ok() {}\n");
	put("civ3/ui/form.cpp", two);
	expect("an added use fails", run(root, false, sink, sink) == 1);
	expect("--write refuses a rise", run(root, true, sink, sink) == 1);
	expect("a refused --write leaves the baseline", read_baseline(root / baseline_path)["civ3/ui/form.cpp"] == 1);
	put("civ3/ui/form.cpp", one);
	put("jgl/surface.cpp", one);
	expect("a new file's use fails", run(root, false, sink, sink) == 1);
	expect("--write refuses a new file", run(root, true, sink, sink) == 1);
	put("jgl/surface.cpp", "");
	put("civ3/ui/form.cpp", "void f(rc::Cpu& c) {}\n");
	expect("a removed use fails until the baseline is lowered", run(root, false, sink, sink) == 1);
	expect("--write lowers the baseline", run(root, true, sink, sink) == 0);
	expect("--write removes a file with none", read_baseline(root / baseline_path).empty());
	expect("the lowered baseline holds", run(root, false, sink, sink) == 0);
	fs::remove_all(root);
	if (failed) return 1;
	std::cout << "guest_boundary: self-test passed\n";
	return 0;
}

} // namespace

int main(int argc, char** argv) {
	const std::vector<std::string> args(argv + 1, argv + argc);
	if (args.size() == 1 && args[0] == "--self-test") return self_test();
	if (args.size() == 1 || (args.size() == 2 && args[1] == "--write"))
		return run(args[0], args.size() == 2, std::cout, std::cerr);
	std::cerr << "usage: guest_boundary_test <repository> [--write] | --self-test\n";
	return 2;
}
