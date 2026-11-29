// The game's rules reach the interface only through the boundary that the
// game layer declares, so no civ3/ui/ header may be reached from civ3/game/
// or civ3/include/civ3/game/, directly or through the headers they include:
// a header elsewhere that includes the interface's is the same back door.
//
// It follows each quoted #include, found next to the including file or under
// an include directory of the build, whatever #if surrounds it, and prints
// for each file of the game layer that reaches a civ3/ui/ header the shortest
// chain of includes that does. --self-test runs it over a tree of its own.
//   ui_ban <repository> | --self-test

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <queue>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* include_dirs[] = {"civ3/include", "jgl/include", "platform/include"};
constexpr const char* checked[] = {"civ3/game", "civ3/include/civ3/game"};
constexpr const char* banned = "civ3/include/civ3/ui/";

// The includes of one repository's files, each read once.
class Includes {
public:
	explicit Includes(const fs::path& root) : root_(root) {}

	// The repository files that `rel` includes, relative to the repository.
	// Includes it can't find (generated or system headers) are left out.
	const std::vector<std::string>& of(const std::string& rel) {
		if (const auto it = known_.find(rel); it != known_.end()) return it->second;
		static const std::regex include(R"re(^\s*#\s*include\s*"([^"]+)")re");
		std::vector<std::string> out;
		std::ifstream in(root_ / rel);
		std::smatch m;
		for (std::string line; std::getline(in, line);) {
			if (!std::regex_search(line, m, include)) continue;
			std::vector<fs::path> candidates{fs::path(rel).parent_path() / m[1].str()};
			for (const char* dir : include_dirs) candidates.push_back(fs::path(dir) / m[1].str());
			for (const fs::path& c : candidates)
				if (fs::is_regular_file(root_ / c)) {
					out.push_back(c.lexically_normal().generic_string());
					break;
				}
		}
		return known_[rel] = std::move(out);
	}

private:
	fs::path root_;
	std::map<std::string, std::vector<std::string>> known_;
};

// The shortest chain of includes from `start` to a banned header, or none.
std::vector<std::string> chain_from(Includes& includes, const std::string& start) {
	std::map<std::string, std::string> from{{start, ""}};
	std::queue<std::string> todo;
	todo.push(start);
	while (!todo.empty()) {
		const std::string at = todo.front();
		todo.pop();
		if (at.starts_with(banned)) {
			std::vector<std::string> chain;
			for (std::string k = at; !k.empty(); k = from[k]) chain.push_back(k);
			std::reverse(chain.begin(), chain.end());
			return chain;
		}
		for (const std::string& next : includes.of(at))
			if (from.emplace(next, at).second) todo.push(next);
	}
	return {};
}

struct Scan {
	size_t files = 0;
	// Each finding's chain of includes, "a -> b -> c".
	std::vector<std::string> findings;
};

// The game layer's files of the repository at `root` that reach a banned
// header.
Scan scan(const fs::path& root) {
	std::vector<std::string> files;
	for (const char* dir : checked) {
		if (!fs::is_directory(root / dir)) continue;
		for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
			const std::string ext = e.path().extension().string();
			if (e.is_regular_file() && (ext == ".cpp" || ext == ".h"))
				files.push_back(fs::relative(e.path(), root).generic_string());
		}
	}
	std::sort(files.begin(), files.end());
	Includes includes(root);
	Scan out;
	out.files = files.size();
	for (const std::string& f : files) {
		const std::vector<std::string> chain = chain_from(includes, f);
		if (chain.empty()) continue;
		std::string line = chain[0];
		for (size_t k = 1; k < chain.size(); ++k) line += " -> " + chain[k];
		out.findings.push_back(std::move(line));
	}
	return out;
}

int check(const fs::path& root) {
	const Scan found = scan(root);
	for (const std::string& f : found.findings) std::cout << f << "\n";
	if (found.findings.empty()) return 0;
	std::cout << found.findings.size() << " of " << found.files << " game-layer files reach a civ3/ui/ header\n";
	return 1;
}

int self_test() {
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const fs::path root = fs::temp_directory_path() / ("ui_ban_self_test_" + std::to_string(stamp));
	const auto put = [&](const std::string& rel, const std::string& text) {
		fs::create_directories((root / rel).parent_path());
		std::ofstream(root / rel, std::ios::binary) << text;
	};
	int failed = 0;
	const auto expect = [&](const std::string& what, const std::vector<std::string>& want) {
		const std::vector<std::string> got = scan(root).findings;
		if (got == want) return;
		std::cerr << "self-test: " << what << ": " << got.size() << " findings, not " << want.size() << "\n";
		for (const std::string& g : got) std::cerr << "  got " << g << "\n";
		for (const std::string& g : want) std::cerr << "  want " << g << "\n";
		++failed;
	};
	put("civ3/include/civ3/ui/x.h", "#pragma once\n");
	put("civ3/include/civ3/engine/clean.h", "#pragma once\n#include <vector>\n#include \"civ3/generated.h\"\n");
	put("civ3/game/clean.cpp", "#include \"civ3/engine/clean.h\"\n");
	// Files outside the game layer may include the interface's headers.
	put("civ3/ui/screen.cpp", "#include \"civ3/ui/x.h\"\n");
	put("civ3/net/net.cpp", "#include \"civ3/ui/x.h\"\n");
	expect("a clean game file and the interface's own includes", {});

	put("civ3/include/civ3/engine/e.h", "#pragma once\n#include \"civ3/ui/x.h\"\n");
	put("civ3/game/a.cpp", "#include \"civ3/engine/clean.h\"\n  #  include \"civ3/engine/e.h\"\n");
	expect("a game file through an engine header",
	       {"civ3/game/a.cpp -> civ3/include/civ3/engine/e.h -> civ3/include/civ3/ui/x.h"});
	fs::remove(root / "civ3/game/a.cpp");

	put("civ3/include/civ3/game/g.h", "#pragma once\n#if 0\n#include \"civ3/ui/x.h\"\n#endif\n");
	expect("a game header's include inside an #if", {"civ3/include/civ3/game/g.h -> civ3/include/civ3/ui/x.h"});
	fs::remove(root / "civ3/include/civ3/game/g.h");

	put("civ3/game/near/b.cpp", "#include \"local.h\"\n");
	put("civ3/game/near/local.h", "#include \"civ3/ui/x.h\"\n");
	expect("an include found next to its file",
	       {"civ3/game/near/b.cpp -> civ3/game/near/local.h -> civ3/include/civ3/ui/x.h",
	        "civ3/game/near/local.h -> civ3/include/civ3/ui/x.h"});
	fs::remove_all(root);
	if (!failed) std::cout << "ui_ban: self-test passed\n";
	return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
	if (argc == 2 && std::string(argv[1]) == "--self-test") return self_test();
	if (argc != 2) {
		std::cerr << "usage: ui_ban <repository> | --self-test\n";
		return 2;
	}
	return check(argv[1]);
}
