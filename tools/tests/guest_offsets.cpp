// Hand-written code (civ3/ and jgl/) reaches the game's structures through
// typed views (civ3/include/civ3/guest/view.h), not through a raw accessor at a
// base plus a constant offset: `rc::rd32(c.mem, city + 0x10)` hides which
// field it means, and such an offset once left the debug unit-creation
// tool's popup blank (#395). This test holds each file to its count in
// guest_offsets.baseline: more is a new raw access, and fewer means the
// same commit lowers the baseline, so the count can't creep back up.
//
// What counts is a call of a raw accessor whose address is a sum of an
// integer literal and something else (`a + 0x10`, `c.esp + 4`,
// `rd32(c.mem, p) - 8`). The accessors are rc/guest.h's reads and writes,
// civ3::ptr, and a file's own wrappers of them: a one-statement function or
// lambda that passes a sum including one of its parameters, and no literal,
// as an accessor's address, so `i32(0x10)` counts where i32 reads `f + at`.
// A bare address (`rd32(c.mem, 0x00a52e98)`) is a missing name rather than
// a field (#397): it is counted apart and never fails. Comments and strings
// don't count, and a call may span lines. Not checked, as not hand-written
// game code: the backing directory (civ3/include/civ3/guest/), which the
// views are built on, the testing aids of civ3/state/, and the unit tests in
// test/.
//   guest_offsets_test <repository>           check against the baseline
//   guest_offsets_test <repository> --write   lower the baseline to the counts
//   guest_offsets_test --self-test            check the scanner and the baseline

#include <algorithm>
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

constexpr const char* baseline_path = "tools/tests/guest_offsets.baseline";

// rc/guest.h's accessors, which take the address last (reads) or before the
// value (writes), and civ3::ptr (hand_written.h).
const std::vector<std::string> reads = {
	"rd8", "rd16", "rd32", "rd64", "rdf32", "rdf64", "rdT", "ldf32", "ldf64",
	"rd8_at", "rd16_at", "rd32_at", "rd64_at", "rdf32_at", "rdf64_at", "rdT_at", "ldf32_at", "ldf64_at",
	"ptr",
};
const std::vector<std::string> writes = {
	"wr8", "wr16", "wr32", "wr64", "wrf32", "wrf64", "wrT",
	"wr8_at", "wr16_at", "wr32_at", "wr64_at", "wrf32_at", "wrf64_at", "wrT_at",
};
// What may qualify an accessor's name.
const std::vector<std::string> namespaces = {"rc", "civ3", "jgl", "hle"};

bool word_char(char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; }

bool contains(const std::vector<std::string>& v, std::string_view s) {
	return std::find(v.begin(), v.end(), s) != v.end();
}

std::string trim(std::string_view s) {
	const size_t b = s.find_first_not_of(" \t\r\n");
	if (b == std::string_view::npos) return {};
	return std::string(s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1));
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

// The position of the bracket that closes the one at `open`, or npos.
size_t closing(const std::string& s, size_t open) {
	int depth = 0;
	for (size_t i = open; i < s.size(); ++i) {
		if (s[i] == '(' || s[i] == '[' || s[i] == '{') ++depth;
		else if ((s[i] == ')' || s[i] == ']' || s[i] == '}') && --depth == 0) return i;
	}
	return std::string::npos;
}

std::vector<std::string> split_args(std::string_view s) {
	std::vector<std::string> out;
	if (trim(s).empty()) return out;
	int depth = 0;
	size_t from = 0;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '(' || s[i] == '[' || s[i] == '{') ++depth;
		else if (s[i] == ')' || s[i] == ']' || s[i] == '}') --depth;
		else if (s[i] == ',' && depth == 0) {
			out.push_back(trim(s.substr(from, i - from)));
			from = i + 1;
		}
	}
	out.push_back(trim(s.substr(from)));
	return out;
}

// A term of an address and the sign before it.
struct Term {
	char sign;
	std::string text;
};

// The top-level terms of a sum: `a + rd32(m, b + 4) - 8` is a, rd32(...), 8.
std::vector<Term> terms(std::string e) {
	e = trim(e);
	while (e.size() > 1 && e.front() == '(' && closing(e, 0) == e.size() - 1) e = trim(e.substr(1, e.size() - 2));
	std::vector<Term> out;
	int depth = 0;
	char sign = '+';
	size_t from = 0;
	bool operand = false;  // whether what precedes is an operand, so a sign is binary
	for (size_t i = 0; i < e.size(); ++i) {
		const char ch = e[i];
		if (ch == '(' || ch == '[' || ch == '{') ++depth;
		else if (ch == ')' || ch == ']' || ch == '}') --depth;
		const bool pair = i + 1 < e.size() && (e[i + 1] == ch || (ch == '-' && e[i + 1] == '>'));
		if (depth == 0 && (ch == '+' || ch == '-') && operand && !pair) {
			out.push_back({sign, trim(e.substr(from, i - from))});
			sign = ch;
			from = i + 1;
			operand = false;
			continue;
		}
		if (pair && (ch == '+' || ch == '-')) {
			++i;
			continue;
		}
		if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') operand = word_char(ch) || ch == ')' || ch == ']';
	}
	out.push_back({sign, trim(e.substr(from))});
	return out;
}

bool space(char ch) { return std::isspace(static_cast<unsigned char>(ch)); }

// A hex or decimal integer literal, with or without a suffix.
bool literal(std::string_view t) {
	const bool hex = t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X');
	size_t i = hex ? 2 : 0;
	const size_t digits = i;
	for (; i < t.size(); ++i) {
		const auto ch = static_cast<unsigned char>(t[i]);
		if (!(hex ? std::isxdigit(ch) : std::isdigit(ch))) break;
	}
	if (i == digits) return false;
	while (i < t.size() && std::string_view("uUlL").find(t[i]) != std::string_view::npos) ++i;
	return i == t.size();
}

// A file's own accessor: its parameter count, and its address as terms,
// each a parameter (by index) or text from the wrapper's scope.
struct Wrapper {
	size_t pos;
	size_t params;
	std::vector<std::pair<Term, int>> address;
};

struct Found {
	int line;
	std::string call;
};

struct Scan {
	std::vector<Found> offsets;
	int absolute = 0;
};

class Scanner {
public:
	explicit Scanner(const std::string& source) : s(strip(source)) {
		// Wrappers of wrappers: until no new one turns up.
		for (size_t known = SIZE_MAX; known != count_wrappers();) {
			known = count_wrappers();
			find_wrappers();
		}
	}

	Scan scan() const {
		Scan out;
		for_each_call(0, s.size(), [&](size_t at, size_t end, const std::string& address) {
			const std::vector<Term> ts = terms(address);
			const auto lit = std::count_if(ts.begin(), ts.end(), [](const Term& t) { return literal(t.text); });
			if (lit == 0) return;
			if (static_cast<size_t>(lit) == ts.size()) {
				++out.absolute;
				return;
			}
			std::string call;
			for (size_t k = at; k <= end; ++k)
				if (!space(s[k])) call += s[k];
				else if (call.back() != ' ') call += ' ';
			const auto line = std::count(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(at), '\n');
			out.offsets.push_back({1 + static_cast<int>(line), call});
		});
		return out;
	}

private:
	std::string s;
	std::map<std::string, std::vector<Wrapper>> wrappers;

	size_t count_wrappers() const {
		size_t n = 0;
		for (const auto& [_, v] : wrappers) n += v.size();
		return n;
	}

	// The address a call passes, or false when the name isn't an accessor
	// with that many arguments here.
	bool address_of(const std::string& name, size_t at, const std::vector<std::string>& args, std::string& out) const {
		if (auto it = wrappers.find(name); it != wrappers.end()) {
			// The nearest definition before the call, else the first after.
			const Wrapper* w = nullptr;
			for (const Wrapper& c : it->second)
				if (c.params == args.size() && (!w || c.pos < at)) w = &c;
			if (w) {
				out.clear();
				for (const auto& [term, param] : w->address) {
					if (!out.empty() || term.sign == '-') out += std::string(" ") + term.sign + " ";
					out += param >= 0 ? args[static_cast<size_t>(param)] : term.text;
				}
				return true;
			}
		}
		if (contains(reads, name) && !args.empty()) {
			out = args.back();
			return true;
		}
		if (contains(writes, name) && args.size() >= 2) {
			out = args[args.size() - 2];
			return true;
		}
		return false;
	}

	// Calls fn(name's position, closing parenthesis, address) for each
	// accessor call in [from, to).
	template <class Fn> void for_each_call(size_t from, size_t to, Fn&& fn, std::string_view skip = {}) const {
		for (size_t i = from; i < to; ++i) {
			if (!word_start(i)) continue;
			size_t e = i;
			while (e < to && word_char(s[e])) ++e;
			const std::string name = s.substr(i, e - i);
			const size_t start = i;
			i = e - 1;
			if (name == skip) continue;
			size_t b = start;
			while (b > 0 && space(s[b - 1])) --b;
			if (b > 0 && (s[b - 1] == '.' || (s[b - 1] == '>' && b > 1 && s[b - 2] == '-'))) continue;
			if (b > 1 && s[b - 1] == ':' && s[b - 2] == ':') {
				size_t q = b - 2;
				while (q > 0 && word_char(s[q - 1])) --q;
				if (!contains(namespaces, s.substr(q, b - 2 - q))) continue;
			}
			size_t p = skip_space(e, to);
			if (p < to && s[p] == '<') {
				const size_t close = s.find_first_of(">;(){}", p);
				if (close == std::string::npos || s[close] != '>') continue;
				p = skip_space(close + 1, to);
			}
			if (p >= to || s[p] != '(') continue;
			const size_t close = closing(s, p);
			if (close == std::string::npos) continue;
			const std::vector<std::string> args = split_args(std::string_view(s).substr(p + 1, close - p - 1));
			std::string address;
			if (address_of(name, start, args, address)) fn(start, close, address);
		}
	}

	// A one-statement body passing a sum of parameters, and no literal, as
	// an accessor's address makes `name` a wrapper.
	void consider(const std::string& name, size_t pos, const std::string& params, size_t open) {
		static const std::vector<std::string> keywords = {"if", "for", "while", "switch", "catch", "return", "sizeof",
		                                                   "decltype", "alignof", "static_assert"};
		if (contains(keywords, name)) return;
		const size_t close = closing(s, open);
		if (close == std::string::npos) return;
		const std::string body = s.substr(open + 1, close - open - 1);
		if (std::count(body.begin(), body.end(), ';') != 1 || body.find('{') != std::string::npos) return;
		std::vector<std::string> names;
		for (const std::string& p : split_args(params)) {
			const std::string decl = trim(p.substr(0, p.find('=')));
			size_t e = decl.size();
			size_t b = e;
			while (b > 0 && word_char(decl[b - 1])) --b;
			names.push_back(decl.substr(b, e - b));
		}
		auto& list = wrappers[name];
		if (std::any_of(list.begin(), list.end(), [&](const Wrapper& w) { return w.pos == pos; })) return;
		bool done = false;
		for_each_call(open + 1, close, [&](size_t, size_t, const std::string& address) {
			if (done) return;
			done = true;
			Wrapper w{pos, names.size(), {}};
			bool has_param = false;
			for (const Term& t : terms(address)) {
				if (literal(t.text)) return;
				const auto it = std::find(names.begin(), names.end(), t.text);
				const int param = it == names.end() ? -1 : static_cast<int>(it - names.begin());
				has_param |= param >= 0;
				w.address.push_back({t, param});
			}
			if (has_param) list.push_back(w);
		}, name);
		if (list.empty()) wrappers.erase(name);
	}

	bool word_start(size_t i) const {
		return word_char(s[i]) && !(i > 0 && word_char(s[i - 1])) && !std::isdigit(static_cast<unsigned char>(s[i]));
	}

	size_t skip_space(size_t p, size_t to) const {
		while (p < to && space(s[p])) ++p;
		return p;
	}

	// Each `name = [captures](params) {` and `name(params) {`, with what may
	// come before the body (const, noexcept, mutable, a return type).
	void find_wrappers() {
		for (size_t i = 0; i < s.size(); ++i) {
			if (!word_start(i)) continue;
			size_t e = i;
			while (e < s.size() && word_char(s[e])) ++e;
			const size_t pos = i;
			i = e - 1;
			size_t p = skip_space(e, s.size());
			if (p + 1 < s.size() && s[p] == '=' && s[p + 1] != '=') {
				p = skip_space(p + 1, s.size());
				if (p >= s.size() || s[p] != '[') continue;
				const size_t captures = closing(s, p);
				if (captures == std::string::npos) continue;
				p = skip_space(captures + 1, s.size());
			}
			if (p >= s.size() || s[p] != '(') continue;
			const size_t close = closing(s, p);
			if (close == std::string::npos) continue;
			const std::string params = s.substr(p + 1, close - p - 1);
			if (params.find_first_of("()") != std::string::npos) continue;
			size_t q = close + 1;
			while (q < s.size() && (word_char(s[q]) || space(s[q]) || std::string_view(":<>*&-").find(s[q]) != s.npos)) ++q;
			if (q < s.size() && s[q] == '{') consider(s.substr(pos, e - pos), pos, params, q);
		}
	}
};

bool checked(const std::string& rel) {
	return !rel.starts_with("civ3/include/civ3/guest/") && !rel.starts_with("civ3/state/") &&
	       rel.find("/test/") == std::string::npos;
}

// Each checked file's constant-offset accesses, and the bare addresses.
std::map<std::string, std::vector<Found>> scan_tree(const fs::path& root, int& absolute) {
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
			const Scan found = Scanner(text.str()).scan();
			absolute += found.absolute;
			out[rel] = found.offsets;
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

// Checks the tree against its baseline, or with `write` lowers the baseline.
int run(const fs::path& root, bool write, std::ostream& out, std::ostream& err) {
	int absolute = 0;
	const auto found = scan_tree(root, absolute);
	if (found.empty()) {
		err << "guest_offsets: no sources under " << root << "\n";
		return 2;
	}
	const fs::path baseline_file = root / baseline_path;
	const auto baseline = read_baseline(baseline_file);
	int rose = 0, fell = 0, total = 0;
	for (const auto& [rel, list] : found) {
		const int n = static_cast<int>(list.size());
		const auto it = baseline.find(rel);
		const int allowed = it == baseline.end() ? 0 : it->second;
		total += n;
		if (n > allowed) {
			++rose;
			err << rel << ": " << n << " raw guest accesses at a constant offset, the baseline allows " << allowed
			    << ": use a typed view (civ3/include/civ3/guest/view.h), or A(i) for a stack argument\n";
			for (const Found& f : list) err << "  " << rel << ":" << f.line << ": " << f.call << "\n";
		} else if (n < allowed) {
			++fell;
			if (!write)
				err << rel << ": " << n << " raw guest accesses at a constant offset, down from " << allowed << ": lower "
				    << baseline_path << " (guest_offsets_test <repository> --write)\n";
		}
	}
	for (const auto& [rel, allowed] : baseline)
		if (!found.contains(rel)) {
			++fell;
			if (!write) err << rel << ": in " << baseline_path << " but not a checked source: remove its line\n";
		}
	if (write) {
		if (rose) {
			err << "guest_offsets: not written: --write only lowers the baseline; raising a file's line is a hand edit\n";
			return 1;
		}
		std::ofstream o(baseline_file, std::ios::binary);
		o << "# Raw guest accesses at a constant offset in each file of hand-written code, which\n"
		  << "# tools/tests/guest_offsets.cpp holds them to. Lower a line when converting to typed\n"
		  << "# views (guest_offsets_test <repository> --write); never raise one.\n";
		for (const auto& [rel, list] : found)
			if (!list.empty()) o << rel << " " << list.size() << "\n";
		out << "guest_offsets: wrote " << baseline_path << ", " << total << " accesses\n";
		return 0;
	}
	if (rose || fell) return 1;
	out << "guest_offsets: " << total << " raw guest accesses at a constant offset, as the baseline; " << absolute
	    << " at a bare address (#397)\n";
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
	const auto offsets = [](const std::string& src) { return Scanner(src).scan().offsets.size(); };

	expect("a read at a constant offset", offsets("x = rc::rd32(c.mem, city + 0x10);") == 1);
	expect("a write at a constant offset, not its value", offsets("rc::wr32(c.mem, city + 4, v + 1);") == 1);
	expect("a write's value alone", offsets("rc::wr32(c.mem, city, rc::rd32(c.mem, b) + 1);") == 0);
	expect("a call over lines", offsets("rc::rd16(c.mem,\n\tcity\n\t+ 0x3a);") == 1);
	expect("nested accesses", offsets("rc::rd8(c.mem, rc::rd32(c.mem, a + 8) + 2);") == 2);
	expect("civ3::ptr", offsets("civ3::ptr<char>(c, city + 0x20);") == 1);
	expect("a template accessor", offsets("rc::rdT<int16_t>(c.mem, a - 2);") == 1);
	expect("an index is not constant", offsets("rc::rd32(c.mem, table + 4 * i);") == 0);
	expect("a comment", offsets("// rc::rd32(c.mem, city + 0x10)\n/* rc::wr8(c.mem, a + 1, 0); */") == 0);
	expect("a string", offsets(R"x(log("rc::rd32(c.mem, city + 0x10)"); f('"');)x") == 0);
	expect("a member of the same name", offsets("view.rd32(c.mem, a + 4); p->wr8(m, a + 1, 0);") == 0);
	expect("another namespace's", offsets("other::rd32(c.mem, a + 4);") == 0);
	const Scan bare = Scanner("rc::rd32(c.mem, 0x00a52e98); rc::rd32(c.mem, 0xa52e98 + 4);").scan();
	expect("a bare address is counted apart", bare.offsets.empty() && bare.absolute == 2);
	expect("a function wrapper", offsets("uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }\n"
	                                     "int f(Cpu& c, uint32_t x) { return rd(c, x + 0x18) + rd(c, x); }") == 1);
	expect("a lambda wrapper over a base",
	       offsets("const auto i32 = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, f + at)); };\n"
	               "y = i32(0x20) + i32(at);") == 1);
	expect("a wrapper of a wrapper",
	       offsets("uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }\n"
	               "int32_t rds(const Cpu& c, uint32_t a) { return static_cast<int32_t>(rd(c, a)); }\n"
	               "z = rds(c, b + 4);") == 1);
	expect("a field's reader is no wrapper",
	       offsets("uint32_t width(const Cpu& c, uint32_t s) { return rc::rd32(c.mem, s + 0x10); }\n"
	               "w = width(c, s + 4);") == 1);

	// The baseline, in a tree of its own.
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const fs::path root = fs::temp_directory_path() / ("guest_offsets_self_test_" + std::to_string(stamp));
	fs::remove_all(root);
	fs::create_directories(root / "civ3/ui");
	fs::create_directories(root / "civ3/state");
	fs::create_directories(root / "civ3/test");
	fs::create_directories(root / "civ3/include/civ3/guest");
	fs::create_directories(root / "tools/tests");
	const auto put = [&](const char* rel, const std::string& text) {
		std::ofstream(root / rel, std::ios::binary) << text;
	};
	const std::string one = "void f(rc::Cpu& c, uint32_t a) { rc::wr32(c.mem, a + 0x10, 1); }\n";
	const std::string two = one + "void g(rc::Cpu& c, uint32_t a) { rc::rd8(c.mem,\n\ta + 3); }\n";
	put("civ3/ui/form.cpp", one);
	for (const char* rel : {"civ3/state/aid.cpp", "civ3/test/view_test.cpp", "civ3/include/civ3/guest/view.h"}) put(rel, two);
	put(baseline_path, "civ3/ui/form.cpp 1\n");
	std::ostringstream sink;
	expect("the tree as its baseline", run(root, false, sink, sink) == 0);
	put("civ3/ui/form.cpp", two);
	expect("an added access fails", run(root, false, sink, sink) == 1);
	expect("--write refuses a rise", run(root, true, sink, sink) == 1);
	expect("a refused --write leaves the baseline", read_baseline(root / baseline_path)["civ3/ui/form.cpp"] == 1);
	put("civ3/ui/new.cpp", one);
	put("civ3/ui/form.cpp", one);
	expect("a new file fails", run(root, false, sink, sink) == 1);
	expect("--write refuses a new file", run(root, true, sink, sink) == 1);
	put("civ3/ui/new.cpp", "");
	put("civ3/ui/form.cpp", "\n");
	expect("a removed access fails until the baseline is lowered", run(root, false, sink, sink) == 1);
	expect("--write lowers the baseline", run(root, true, sink, sink) == 0);
	expect("--write removes a file with none", read_baseline(root / baseline_path).empty());
	expect("the lowered baseline holds", run(root, false, sink, sink) == 0);
	fs::remove_all(root);
	if (failed) return 1;
	std::cout << "guest_offsets: self-test passed\n";
	return 0;
}

}  // namespace

int main(int argc, char** argv) {
	const std::vector<std::string> args(argv + 1, argv + argc);
	if (args.size() == 1 && args[0] == "--self-test") return self_test();
	if (args.size() == 1 || (args.size() == 2 && args[1] == "--write"))
		return run(args[0], args.size() == 2, std::cout, std::cerr);
	std::cerr << "usage: guest_offsets_test <repository> [--write] | --self-test\n";
	return 2;
}
