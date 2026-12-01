// The original's mutable globals keep to their places. A global one file
// uses is private to it, in that file's unnamed namespace; a global several
// files use is a member of one of the five owner structs, each in its own
// header; a part of another global is declared beside its owner. Each
// original global is declared once. New state of this port's own, which has
// no original address, is ordinary C++ and none of this check's business.
//
// It fails on CIV3_GLOBAL, CIV3_GLOBAL_INIT, JGL_GLOBAL or JGL_GLOBAL_INIT
// outside a .cpp file's unnamed namespace; on CIV3_SHARED, CIV3_SHARED_INIT,
// JGL_SHARED or JGL_SHARED_INIT outside the owner headers; on
// CIV3_GLOBAL_PART outside both; on a symbol declared twice; and on a
// global's registration written by hand (GlobalDefinition, detail::variable)
// outside the headers that define them.
//   globals_check <repository>    check civ3/, jgl/ and src/
//   globals_check --self-test     check the scanner on files made for it

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

const std::string rules_owner = "civ3/include/civ3/game/state.h";
const std::set<std::string> owner_headers = {
	rules_owner, "civ3/include/civ3/ui/state.h", "civ3/include/civ3/engine/state.h",
	"civ3/include/civ3/net/state.h", "jgl/include/jgl/state.h",
};
// The headers that define the declaration macros and the registry.
const std::set<std::string> machinery = {
	"civ3/include/civ3/globals.h", "civ3/include/civ3/literals.h", "civ3/include/civ3/exe_names.h",
	"civ3/include/civ3/jgl_names.h",
};

// The text with comments, string and character literals blanked, so that
// braces and names in them count for nothing; lines keep their places.
std::string code(const std::string& text) {
	std::string out = text;
	enum { plain, line, block, str, chr, raw } state = plain;
	std::string raw_end;
	for (size_t i = 0; i < out.size(); ++i) {
		const char c = out[i], next = i + 1 < out.size() ? out[i + 1] : '\0';
		switch (state) {
		case plain:
			if (c == '/' && next == '/') state = line;
			else if (c == '/' && next == '*') state = block;
			else if (c == 'R' && next == '"' && (i == 0 || !(std::isalnum(static_cast<unsigned char>(out[i - 1])) || out[i - 1] == '_'))) {
				const size_t open = out.find('(', i + 2);
				raw_end = ")" + out.substr(i + 2, open - i - 2) + "\"";
				state = raw;
				i = open;
				continue;
			} else if (c == '"') state = str;
			else if (c == '\'' && !(i > 0 && std::isxdigit(static_cast<unsigned char>(out[i - 1])))) state = chr;
			continue;
		case line:
			if (c == '\n') state = plain;
			else out[i] = ' ';
			continue;
		case block:
			if (c == '*' && next == '/') {
				out[i] = out[i + 1] = ' ';
				++i;
				state = plain;
			} else if (c != '\n') out[i] = ' ';
			continue;
		case str:
		case chr:
			if (c == '\\') {
				out[i] = ' ';
				if (i + 1 < out.size() && out[i + 1] != '\n') out[++i] = ' ';
			} else if (c == (state == str ? '"' : '\'')) state = plain;
			else if (c != '\n') out[i] = ' ';
			continue;
		case raw:
			if (out.compare(i, raw_end.size(), raw_end) == 0) {
				i += raw_end.size() - 1;
				state = plain;
			} else if (c != '\n') out[i] = ' ';
			continue;
		}
	}
	return out;
}

struct Declaration {
	std::string kind, symbol, where;
};

// What is wrong with the file at `rel`, and the declarations it holds.
std::vector<std::string> findings(const std::string& rel, const std::string& text, std::vector<Declaration>& found) {
	std::vector<std::string> out;
	if (machinery.contains(rel)) return out;
	const bool cpp = rel.ends_with(".cpp"), owner = owner_headers.contains(rel);
	const std::string src = code(text);
	static const std::regex word(
		R"(\b(CIV3_GLOBAL_INIT|CIV3_GLOBAL_PART|CIV3_GLOBAL|JGL_GLOBAL_INIT|JGL_GLOBAL|CIV3_SHARED_INIT|CIV3_SHARED|JGL_SHARED_INIT|JGL_SHARED)\s*\(|\bnamespace(\s+[\w:]+)?\s*\{|[{}]|\b(GlobalDefinition|detail::variable)\b)");
	// Each open brace: whether it opens an unnamed namespace.
	std::vector<bool> braces;
	int line = 1;
	size_t counted = 0;
	for (auto it = std::sregex_iterator(src.begin(), src.end(), word); it != std::sregex_iterator(); ++it) {
		const auto& m = *it;
		line += static_cast<int>(std::count(src.begin() + counted, src.begin() + m.position(), '\n'));
		counted = m.position();
		const std::string where = rel + ":" + std::to_string(line) + ": ";
		const std::string tok = m.str();
		if (tok == "{") braces.push_back(false);
		else if (tok == "}") {
			if (!braces.empty()) braces.pop_back();
		} else if (tok.starts_with("namespace")) braces.push_back(!m[2].matched);
		else if (m[3].matched) out.push_back(where + "a global registered by hand");
		else {
			const std::string kind = m[1].str();
			const bool unnamed = std::find(braces.begin(), braces.end(), true) != braces.end();
			const bool shared = kind.find("SHARED") != std::string::npos;
			const bool part = kind == "CIV3_GLOBAL_PART";
			if (shared && !owner) out.push_back(where + kind + " outside an owner header");
			if (!shared && !part && !(cpp && unnamed)) out.push_back(where + kind + " outside a .cpp file's unnamed namespace");
			if (part && !owner && !(cpp && unnamed)) out.push_back(where + kind + " away from its owner");
			// The symbol: the second argument, or the third for an owner's member.
			size_t at = m.position() + m.length();
			std::vector<std::string> args(1);
			for (int depth = 1; at < src.size() && depth; ++at) {
				const char c = src[at];
				if (c == '(' || c == '<' || c == '[' || c == '{') ++depth;
				else if (c == ')' || c == '>' || c == ']' || c == '}') --depth;
				if (depth == 1 && c == ',') args.emplace_back();
				else if (depth && !std::isspace(static_cast<unsigned char>(c))) args.back() += c;
			}
			const size_t index = shared ? 2 : 1;
			if (args.size() > index)
				found.push_back({kind.starts_with("JGL") ? "jgl" : "civ3", args[index], where});
		}
	}
	return out;
}

std::vector<std::string> duplicates(const std::vector<Declaration>& all) {
	std::vector<std::string> out;
	std::map<std::string, std::string> first;
	for (const auto& d : all) {
		const auto [it, fresh] = first.emplace(d.kind + "::" + d.symbol, d.where);
		if (!fresh) out.push_back(d.where + d.symbol + " declared again (first at " + it->second.substr(0, it->second.size() - 2) + ")");
	}
	return out;
}

std::string read(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::ostringstream s;
	s << in.rdbuf();
	return s.str();
}

// Use the registered names so a new shared global is covered immediately.
std::set<std::string> rule_accessors(const std::string& header) {
	const std::string src = code(header);
	static const std::regex binding(R"(\bCIV3_(?:SHARED(?:_INIT)?|GLOBAL_PART)\s*\(\s*(\w+))");
	std::set<std::string> names;
	for (std::sregex_iterator it(src.begin(), src.end(), binding), end; it != end; ++it)
		names.insert((*it)[1].str());
	return names;
}

// The lifetime registry calls functions without arguments, C++ destructors have no
// parameters, and the two audio callbacks have the sound engine's signature.
bool callback_body(const std::string& src, size_t at) {
	static const std::regex signature(
		R"((?:(?:void|uint32_t) (?:civ3::(?:game|scenario)::)?\w+_destroy\(\)|civ3::(?:ScenarioBase::~ScenarioBase|biq::Flavors::~Flavors)\(\)|uint32_t civ3::game::(?:button_hover_sound_play\(\)|unit_sound_event\(void\* sounds, uint32_t\)))\s*\{)");
	for (std::sregex_iterator it(src.begin(), src.end(), signature), end; it != end; ++it) {
		const size_t body = it->position() + it->length();
		if (body > at) break;
		unsigned depth = 1;
		for (size_t i = body; i < at && depth; ++i) {
			if (src[i] == '{') ++depth;
			if (src[i] == '}') --depth;
		}
		if (depth) return true;
	}
	return false;
}

std::vector<std::string> rule_state_reads(const std::string& rel, const std::string& text,
                                         const std::set<std::string>& accessors) {
	std::vector<std::string> out;
	if (!rel.starts_with("civ3/game/") && !rel.starts_with("civ3/include/civ3/game/")) return out;
	const std::string src = code(text);
	static const std::regex use(R"(\b(\w+)\s*\(\s*\)|\bgame_state\b)");
	for (std::sregex_iterator it(src.begin(), src.end(), use), end; it != end; ++it) {
		const auto& match = *it;
		const size_t at = match.position();
		if (match[1].matched) {
			if (!accessors.contains(match[1].str())) continue;
		} else {
			if (rel == rules_owner) {
				const size_t start = src.rfind('\n', at) + 1;
				const auto prefix = std::string_view(src).substr(start, at - start);
				if (prefix.starts_with("CIV3_SHARED") || prefix.starts_with("CIV3_GLOBAL_PART(") ||
				    prefix == "inline GameState& ") continue;
			}
			if (callback_body(src, at)) continue;
		}
		const auto line = 1 + std::count(src.begin(), src.begin() + at, '\n');
		out.push_back(rel + ":" + std::to_string(line) + ": pass game state explicitly at " + match.str());
	}
	return out;
}

int check(const fs::path& root) {
	std::vector<std::string> out;
	std::vector<Declaration> all;
	std::vector<std::string> rels;
	for (const char* top : {"civ3", "jgl", "src"})
		for (const auto& e : fs::recursive_directory_iterator(root / top)) {
			const std::string ext = e.path().extension().string();
			if (e.is_regular_file() && (ext == ".cpp" || ext == ".h")) rels.push_back(fs::relative(e.path(), root).generic_string());
		}
	std::sort(rels.begin(), rels.end());
	const auto accessors = rule_accessors(read(root / rules_owner));
	for (const auto& rel : rels) {
		const std::string text = read(root / rel);
		for (auto& f : findings(rel, text, all)) out.push_back(std::move(f));
		for (auto& f : rule_state_reads(rel, text, accessors)) out.push_back(std::move(f));
	}
	for (auto& f : duplicates(all)) out.push_back(std::move(f));
	for (const auto& f : out) std::cerr << f << "\n";
	if (all.size() < 500) {
		std::cerr << "globals_check: only " << all.size() << " declarations found; is " << root << " the repository?\n";
		return 1;
	}
	return out.empty() ? 0 : 1;
}

int self_test() {
	struct Case {
		const char* rel;
		const char* text;
		size_t expected;
	};
	const Case cases[] = {
		{"civ3/game/a.cpp", "namespace civ3 {\nnamespace {\nCIV3_GLOBAL(x, x, int32_t);\n}\n}\n", 0},
		{"civ3/game/b.cpp", "namespace civ3 {\nCIV3_GLOBAL(y, y, int32_t);\n}\n", 1},
		{"civ3/include/civ3/game/c.h", "namespace civ3 {\nnamespace {\nCIV3_GLOBAL(z, z, int32_t);\n}\n}\n", 1},
		{"civ3/include/civ3/game/state.h", "struct GameState { int32_t w; };\nCIV3_SHARED(w, game_state, w, int32_t);\n", 0},
		{"civ3/include/civ3/game/d.h", "CIV3_SHARED(v, game_state, v, int32_t);\n", 1},
		{"civ3/include/civ3/ui/state.h", "CIV3_GLOBAL_PART(p, p, int32_t, &(the_q().native().p));\n", 0},
		{"civ3/ui/e.cpp", "CIV3_GLOBAL_PART(r, r, int32_t, &(the_q().native().r));\n", 1},
		{"civ3/ui/f.cpp", "// CIV3_GLOBAL(u, u, int32_t);\nconst char* s = \"CIV3_GLOBAL(u, u, int32_t)\";\n", 0},
		{"civ3/ui/g.cpp", "detail::GlobalDefinition d{0, nullptr, 0};\n", 1},
		{"civ3/ui/h.cpp", "namespace { CIV3_GLOBAL_INIT(t, t, Array<int32_t, 2>, {1, 2}); }\n", 0},
	};
	int failed = 0;
	std::vector<Declaration> all;
	for (const auto& c : cases) {
		const auto f = findings(c.rel, c.text, all);
		if (f.size() != c.expected) {
			std::cerr << c.rel << ": " << f.size() << " findings, expected " << c.expected << "\n";
			for (const auto& s : f) std::cerr << "  " << s << "\n";
			++failed;
		}
	}
	std::vector<Declaration> twice;
	findings("civ3/game/i.cpp", "namespace { CIV3_GLOBAL(a, s, int32_t); }\n", twice);
	findings("civ3/include/civ3/game/state.h", "CIV3_SHARED(b, game_state, s, int32_t);\n", twice);
	findings("jgl/j.cpp", "namespace { JGL_GLOBAL(c, s, int32_t); }\n", twice);
	if (duplicates(twice).size() != 1) {
		std::cerr << "a symbol declared twice is not found once\n";
		++failed;
	}
	const auto accessors = rule_accessors("CIV3_SHARED(x, game_state, x, X); CIV3_SHARED_INIT(y, game_state, y, Y, 1); CIV3_GLOBAL_PART(z, a, Z, &a);");
	const std::string probes = "void f() { x(); ns::y (); z( ); game_state.x; } // x()\n"
	                           "void civ3::game::city_list_destroy() { end(&game_state.city_list); }\n"
	                           "void g(GameState& state) { take(state.x); take(\"game_state\"); }\n"
	                           "void h() { end(&game_state.city_list); }";
	if (rule_state_reads("civ3/game/probe.cpp", probes, accessors).size() != 5 ||
	    !rule_state_reads("civ3/ui/probe.cpp", probes, accessors).empty()) {
		std::cerr << "unexpected findings for explicit game state\n";
		++failed;
	}
	return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
	if (argc == 2 && std::string(argv[1]) == "--self-test") return self_test();
	if (argc != 2) {
		std::cerr << "usage: globals_check <repository> | --self-test\n";
		return 2;
	}
	return check(argv[1]);
}
