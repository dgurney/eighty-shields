// Hand-written code (civ3/ and jgl/) writes guest memory with the host's
// memcpy, memmove, memset and string functions only through
// civ3/include/civ3/guest/hand_written.h's guest_copy, guest_fill, guest_strcpy
// and guest_strcat, which tell the stack and heap audits of the bytes: a
// write they don't see leaves bytes that the stack poison then overwrites
// (#368). This test fails on a call of one of those functions that isn't
// one of the helpers', but where its destination is a host local (`&x`), it
// only measures (snprintf of nullptr), or its line says why it is raw
// (`// raw: <why>`). The testing aids of civ3/state/ and the unit tests are
// not hand-written game code.
//   raw_writes <repository>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
	if (argc != 2) {
		std::cerr << "usage: raw_writes <repository>\n";
		return 2;
	}
	const fs::path root = argv[1];
	// Not a method of the same name (Text::strncpy) or its declaration.
	const std::regex call(R"((^|[^\w.])(memcpy|memmove|memset|strcpy|strncpy|strcat|strncat|sprintf|snprintf|vsnprintf)\(\s*(\S))");
	const std::regex declared(R"(\bvoid\s+$)");
	const std::regex raw(R"(// raw: \S)");
	int found = 0, files = 0;
	for (const char* dir : {"civ3", "jgl"}) {
		for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
			const fs::path& p = e.path();
			const std::string rel = fs::relative(p, root).generic_string();
			if (!e.is_regular_file() || (p.extension() != ".cpp" && p.extension() != ".h")) continue;
			if (rel.starts_with("civ3/state/") || rel.find("/test/") != std::string::npos) continue;
			++files;
			std::ifstream in(p);
			std::string line;
			for (int n = 1; std::getline(in, line); ++n) {
				if (std::regex_search(line, raw)) continue;
				// What a comment says isn't a call.
				const std::string code = line.substr(0, line.find("//"));
				for (auto it = std::sregex_iterator(code.begin(), code.end(), call); it != std::sregex_iterator(); ++it) {
					if (std::regex_search(code.substr(0, static_cast<size_t>(it->position(2))), declared)) continue;
					const std::string first = (*it)[3];
					const auto rest = code.substr(static_cast<size_t>(it->position(3)));
					if (first == "&" || rest.starts_with("nullptr")) continue;
					std::cerr << rel << ":" << n << ": a raw write of guest memory? " << line << "\n";
					++found;
				}
			}
		}
	}
	if (!files) {
		std::cerr << "raw_writes: no sources under " << root << "\n";
		return 2;
	}
	if (found) {
		std::cerr << found << " calls: use civ3::guest_copy, guest_fill, guest_strcpy or guest_strcat, or say why the "
		          << "write is raw with `// raw: <why>` on its line\n";
		return 1;
	}
	return 0;
}
