// No JSON in the tooling (#396). Large JSON files made the checkpoint
// receipts slow, and an allowance that an agent can argue for is where the
// next one comes from, so the ban has no exceptions beyond the configuration
// files whose format their tools dictate, named here: .vscode/'s (the
// editor's), CMakePresets.json and vcpkg.json (the build's), and
// .claude/settings.json and .codex/hooks.json (the agent harnesses').
// Growing that list takes editing this file.
//
// It fails on a file with "json" in its extension, on a JSON module that a
// Python import or a script's Python one-liner names, on "json" in a
// Cargo.toml or in the name of a crate of a Cargo.lock, on a JSON crate's
// path in Rust (`serde_json::`), on CMake's own JSON functions
// (string(JSON)) and a JSON library that CMakeLists.txt or cmake/ finds or
// fetches, on a C or C++ include of a JSON header or a JSON library's name,
// and on a JSON library that vcpkg.json asks for. Tools that speak only JSON can still be used
// through their own filters (`gh --json ... --jq`, jq), which no code here
// imports. Docs (*.md) may mention JSON.
//
// The files are those git lists, tracked and untracked but not ignored: the
// ones a commit can hold. Without git (a source snapshot), the walk of the
// tree leaves out what the top .gitignore ignores, of the forms it uses.
//   json_ban <repository>     check the repository's files
//   json_ban --self-test      check the scanner on files made for it

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* self = "tools/tests/json_ban.cpp";

std::string lower(std::string s) {
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return std::tolower(ch); });
	return s;
}

bool allowed_json(const std::string& rel) {
	return rel.starts_with(".vscode/") || rel == "CMakePresets.json" || rel == "vcpkg.json" ||
	       rel == ".claude/settings.json" || rel == ".codex/hooks.json";
}

// A line's code: what comes before a comment that starts with `marker`.
std::string code_of(const std::string& line, const std::string& marker) {
	const size_t at = line.find(marker);
	return at == std::string::npos ? line : line.substr(0, at);
}

// What is wrong with the file at `rel` (relative, with '/'), whose bytes are
// `text`, one line each.
std::vector<std::string> findings(const std::string& rel, const std::string& text) {
	std::vector<std::string> out;
	const std::string name = rel.substr(rel.rfind('/') + 1);
	const size_t dot = name.rfind('.');
	const std::string ext = dot == std::string::npos || dot == 0 ? "" : lower(name.substr(dot + 1));
	if (ext.find("json") != std::string::npos && !allowed_json(rel)) out.push_back(rel + ": a JSON file");
	if (rel == self || ext == "md" || text.find('\0') != std::string::npos) return out;

	const bool cargo_toml = name == "Cargo.toml", cargo_lock = name == "Cargo.lock";
	const bool rust = ext == "rs";
	const bool cmake = name == "CMakeLists.txt" || ext == "cmake";
	const bool cpp = ext == "c" || ext == "cc" || ext == "cpp" || ext == "h" || ext == "hpp" || ext == "m" ||
	                 ext == "mm";
	const bool vcpkg = rel == "vcpkg.json";
	// Any module with json in its name: json, simplejson, orjson, ujson,
	// json5, ... By import, from-import, __import__ or importlib.
	static const std::regex python(
		R"((^|[\s;'"(])(import\s+([\w.]+(\s+as\s+\w+)?\s*,\s*)*[\w.]*json\w*\b|from\s+[\w.]*json\w*\s+import\b)|\b(__import__|import_module)\(\s*['"][\w.]*json)",
		std::regex::icase);
	static const std::regex lock_name(R"(^\s*name\s*=\s*"[^"]*json)", std::regex::icase);
	static const std::regex rust_path(R"(\b\w*json\w*::|\bextern\s+crate\s+\w*json)", std::regex::icase);
	static const std::regex cpp_include(R"(^\s*#\s*(include|import)\s*[<"][^>"]*json)", std::regex::icase);
	static const std::regex cpp_library(R"(\b(nlohmann|rapidjson|simdjson|cjson|yyjson|jsoncpp|picojson)\b)",
	                                    std::regex::icase);
	// CMake's own JSON functions, and a JSON library found or fetched.
	static const std::regex cmake_json(
		R"(\bstring\s*\(\s*json\b|\b(find_package|find_library|find_path|pkg_check_modules|FetchContent_Declare|ExternalProject_Add)\s*\([^)]*json)",
		std::regex::icase);
	static const std::regex vcpkg_name(R"("name"\s*:\s*"[^"]*json)", std::regex::icase);

	std::istringstream in(text);
	std::string line;
	for (int n = 1; std::getline(in, line); ++n) {
		const std::string where = rel + ":" + std::to_string(n) + ": ";
		if (std::regex_search(line, python)) out.push_back(where + "a JSON module imported");
		if (cargo_toml && lower(code_of(line, "#")).find("json") != std::string::npos)
			out.push_back(where + "JSON in a Cargo manifest");
		if (cargo_lock && std::regex_search(line, lock_name)) out.push_back(where + "a JSON crate locked");
		if (rust && std::regex_search(code_of(line, "//"), rust_path)) out.push_back(where + "a JSON crate used");
		if (cmake && (std::regex_search(code_of(line, "#"), cmake_json) ||
		              std::regex_search(code_of(line, "#"), cpp_library)))
			out.push_back(where + "JSON in the build's CMake code");
		if (cpp && (std::regex_search(line, cpp_include) || std::regex_search(code_of(line, "//"), cpp_library)))
			out.push_back(where + "a JSON library in C or C++");
		if (vcpkg && std::regex_search(line, vcpkg_name)) out.push_back(where + "a JSON library from vcpkg");
	}
	return out;
}

std::string read(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::ostringstream s;
	s << in.rdbuf();
	return s.str();
}

// Whether `text` matches the glob `pattern`, whose * and ? stay within a name.
bool glob(const std::string& pattern, const std::string& text) {
	if (pattern.empty()) return text.empty();
	if (pattern[0] == '*')
		for (size_t k = 0; k <= text.size(); ++k) {
			if (glob(pattern.substr(1), text.substr(k))) return true;
			if (k < text.size() && text[k] == '/') return false;
		}
	return !text.empty() && (pattern[0] == '?' ? text[0] != '/' : pattern[0] == text[0]) &&
	       glob(pattern.substr(1), text.substr(1));
}

struct Ignore {
	std::string pattern;
	bool anchored, dirs;
};

// The top .gitignore's patterns: comments, names and paths, anchored where
// they have a '/' before their end, with * and ?. It throws on other forms,
// which the walk would get wrong.
std::vector<Ignore> ignores(const fs::path& root) {
	std::vector<Ignore> out;
	std::istringstream in(read(root / ".gitignore"));
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;
		if (line[0] == '!' || line.find("**") != std::string::npos || line.find('[') != std::string::npos ||
		    line.find('\\') != std::string::npos)
			throw std::runtime_error(".gitignore's " + line + " is a form the walk doesn't read");
		Ignore ig{line, false, false};
		if (ig.pattern.back() == '/') {
			ig.dirs = true;
			ig.pattern.pop_back();
		}
		ig.anchored = ig.pattern.find('/') != std::string::npos;
		if (ig.pattern[0] == '/') ig.pattern.erase(0, 1);
		out.push_back(ig);
	}
	return out;
}

bool ignored(const std::vector<Ignore>& igs, const std::string& rel, bool dir) {
	const std::string name = rel.substr(rel.rfind('/') + 1);
	return std::any_of(igs.begin(), igs.end(), [&](const Ignore& ig) {
		return (dir || !ig.dirs) && glob(ig.pattern, ig.anchored ? rel : name);
	});
}

// The files to check: git's list, or the walk's without git.
std::vector<std::string> files(const fs::path& root) {
	std::vector<std::string> out;
	if (fs::exists(root / ".git")) {
		const std::string command = "git -C \"" + root.string() + "\" ls-files -z --cached --others --exclude-standard";
#ifdef _WIN32
		FILE* p = _popen(command.c_str(), "rb");
#else
		FILE* p = popen(command.c_str(), "r");
#endif
		if (!p) throw std::runtime_error("can't run git");
		std::string all;
		char buf[65536];
		for (size_t n; (n = fread(buf, 1, sizeof buf, p)) > 0;) all.append(buf, n);
#ifdef _WIN32
		const int status = _pclose(p);
#else
		const int status = pclose(p);
#endif
		if (status != 0) throw std::runtime_error("git ls-files failed");
		for (size_t from = 0, end; (end = all.find('\0', from)) != std::string::npos; from = end + 1)
			out.push_back(all.substr(from, end - from));
		return out;
	}
	const std::vector<Ignore> igs = ignores(root);
	for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
		const std::string rel = fs::relative(it->path(), root).generic_string();
		const bool dir = it->is_directory() && !it->is_symlink();
		if (ignored(igs, rel, dir)) {
			if (dir) it.disable_recursion_pending();
			continue;
		}
		if (dir) continue;
		if (it->path().filename() == ".gitignore" && rel != ".gitignore")
			throw std::runtime_error(rel + ": the walk reads only the top .gitignore");
		out.push_back(rel);
	}
	return out;
}

// The findings of the repository at `root`.
std::vector<std::string> scan(const fs::path& root) {
	std::vector<std::string> out;
	for (const std::string& rel : files(root)) {
		const fs::path p = root / rel;
		// A tracked file deleted in the work tree, or a link, whose bytes
		// git keeps as its target's name.
		if (!fs::is_regular_file(fs::symlink_status(p))) continue;
		for (std::string& f : findings(rel, read(p))) out.push_back(std::move(f));
	}
	return out;
}

int check(const fs::path& root) {
	std::vector<std::string> found;
	try {
		found = scan(root);
	} catch (const std::exception& e) {
		std::cerr << "json_ban: " << e.what() << "\n";
		return 2;
	}
	for (const std::string& f : found) std::cerr << f << "\n";
	if (!found.empty()) {
		std::cerr << found.size() << " findings: JSON is banned in the tooling, with no exceptions beyond the "
		          << "configuration files its tools dictate (" << self << ", AGENTS.md)\n";
		return 1;
	}
	return 0;
}

int self_test() {
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const fs::path root = fs::temp_directory_path() / ("json_ban_self_test_" + std::to_string(stamp));
	const auto put = [&](const std::string& rel, const std::string& text) {
		fs::create_directories((root / rel).parent_path());
		std::ofstream(root / rel, std::ios::binary) << text;
	};
	int failed = 0;
	const auto expect = [&](const std::string& what, size_t want) {
		std::vector<std::string> got;
		try {
			got = scan(root);
		} catch (const std::exception& e) {
			got = {std::string("threw: ") + e.what()};
		}
		if (got.size() != want) {
			std::cerr << "self-test: " << what << ": " << got.size() << " findings, not " << want << "\n";
			for (const std::string& g : got) std::cerr << "  " << g << "\n";
			++failed;
		}
	};
	// The configuration files, and what may mention JSON.
	put(".gitignore", "# ignored\n/build*/\ntools/tester/target/\n");
	put(".vscode/settings.json", "{}\n");
	put(".vscode/launch.json", "{}\n");
	put("CMakePresets.json", "{}\n");
	put("vcpkg.json", "{ \"name\": \"civ3remaster\", \"dependencies\": [ { \"name\": \"sdl3\" } ] }\n");
	put(".claude/settings.json", "{}\n");
	put(".codex/hooks.json", "{}\n");
	put("docs/testing.md", "import json was the old way\n");
	put("CMakeLists.txt", "# vcpkg.json lists Windows' libraries\nadd_test(NAME json_ban COMMAND json_ban_test)\n");
	put("tools/a.sh", "gh issue view 1 --json state --jq .state\njq -r .status\n");
	put("tools/b.py", "import jsonish_lookalike_is_still_json\n");
	expect("allowed files and one import", 1);
	fs::remove(root / "tools/b.py");
	put("tools/b.py", "import os\nfrom pathlib import Path\n");
	put("saves/game.SAV", std::string("import json\0", 12));
	// Ignored outputs: a build's and cargo's.
	put("build/compile_commands.json", "[]\n");
	put("build-clang/x.json", "[]\n");
	put("tools/tester/target/release/x.json", "{}\n");
	expect("ignored outputs and binaries", 0);

	const std::vector<std::pair<std::string, std::string>> banned = {
		{"tools/receipt.json", "{}\n"},
		{"tools/other/target/receipt.json", "{}\n"},
		{"tools/data.jsonl", "{}\n"},
		{".claude/settings.local.json", "{}\n"},
		{"sub/vcpkg.json", "{}\n"},
		{"tools/c.py", "import os, json\n"},
		{"tools/d.py", "from json import loads\n"},
		{"tools/e.py", "import orjson as j\n"},
		{"tools/f.py", "m = importlib.import_module('ujson')\n"},
		{"tools/g.sh", "python3 -c 'import json, sys'\n"},
		{"tools/tester/crates/x/Cargo.toml", "[dependencies]\nserde_json = \"1\"\n"},
		{"tools/tester/Cargo.lock", "[[package]]\nname = \"simd-json\"\n"},
		{"tools/tester/crates/x/src/lib.rs", "let v = serde_json::from_str(s);\n"},
		{"cmake/Deps.cmake", "string(JSON out GET ${text} name)\n"},
		{"cmake/Find.cmake", "find_package(nlohmann_json REQUIRED)\n"},
		{"CMakeLists.txt", "FetchContent_Declare(json URL https://example.com/json.tar.xz)\n"},
		{"hle/src/x.cpp", "#include <nlohmann/json.hpp>\n"},
		{"hle/src/y.cpp", "rapidjson::Document d;\n"},
	};
	for (const auto& [rel, text] : banned) {
		put(rel, text);
		expect(rel, 1);
		fs::remove(root / rel);
	}
	put("vcpkg.json", "{ \"dependencies\": [ { \"name\": \"nlohmann-json\" } ] }\n");
	expect("vcpkg.json asking for a JSON library", 1);
	fs::remove(root / "vcpkg.json");
	put("tools/.gitignore", "*.json\n");
	expect("a nested .gitignore", 1);
	fs::remove_all(root);
	if (!failed) std::cout << "json_ban: self-test passed\n";
	return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
	if (argc == 2 && std::string(argv[1]) == "--self-test") return self_test();
	if (argc != 2) {
		std::cerr << "usage: json_ban <repository> | --self-test\n";
		return 2;
	}
	return check(argv[1]);
}
