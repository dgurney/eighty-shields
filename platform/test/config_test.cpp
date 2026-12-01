// Checks of the remaster's settings file (platform/src/io/config.cpp): the
// defaults written on the first run, settings the remaster no longer has
// dropped from an older file, and the window's size kept in it. Run with
// `ctest --test-dir build`.

#include "check.h"
#include "platform/host/config.h"
#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <filesystem>
#include <iterator>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using platform::host::Config;
using platform::host::config;

static std::string contents(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

int main() {
#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("config_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/config_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
	const fs::path path = root / "civ3remaster.ini";

	// A file as an earlier build wrote it, with some values changed.
	std::ofstream(path, std::ios::binary) << "[Display]\nFullscreen=0\nWindowWidth=1600\nWindowHeight=900\n"
	                                         "Scale=1.5\nFilter=nearest\nForceKeepRes=0\n"
	                                         "[Presentation]\nVSync=0\nFpsCap=30\nPresentMode=immediate\n"
	                                         "[Audio]\n; 0 to 1.\nMasterVolume=0.5\n"
	                                         "[Debug]\nSkipIntro=1\nUpdateRate=90\n";
	platform::host::load_config(path.string());
	const Config& c = config();
	CHECK(c.window_width == 1600 && c.window_height == 900);
	CHECK(c.scale == 1.5);
	CHECK(c.filter == platform::host::ScaleFilter::nearest);
	CHECK(c.present_mode == platform::host::PresentMode::immediate);
	CHECK(c.skip_intro);
	CHECK(c.update_rate == 90);
	// Rewritten without them, keeping every value and moving SkipIntro to [General].
	const std::string text = contents(path);
	CHECK(text == platform::host::settings_text(c));
	for (const char* gone : {"WindowWidth", "ForceKeepRes", "VSync", "FpsCap", "[Audio]", "MasterVolume"})
		CHECK(text.find(gone) == std::string::npos);
	CHECK(text.find("[General]\n") != std::string::npos);
	CHECK(text.find("\nSkipIntro=1\n") != std::string::npos);
	CHECK(text.find("\nSkipIntro=1\n") < text.find("\n[Display]\n"));
	CHECK(text.find("\n[Window]\n") != std::string::npos);
	CHECK(text.find("\nWidth=1600\nHeight=900\n") != std::string::npos);
	CHECK(text.find("\nScale=1.5\n") != std::string::npos);
	CHECK(std::distance(fs::directory_iterator(root), fs::directory_iterator()) == 1);

	// The size kept takes the file as it is now, not as it was loaded.
	{
		std::string edited = text;
		const std::string from = "\nUpdateRate=90\n";
		edited.replace(edited.find(from), from.size(), "\nUpdateRate=100\n");
		std::ofstream(path, std::ios::binary) << edited;
	}
	platform::host::save_window_size(1280, 800);
	CHECK(c.window_width == 1280 && c.window_height == 800);
	const std::string saved = contents(path);
	CHECK(saved.find("\nWidth=1280\nHeight=800\n") != std::string::npos);
	CHECK(saved.find("\nUpdateRate=100\n") != std::string::npos);

	// Remaster settings update live config and rewrite the file while keeping hand edits.
	{
		std::string edited = saved;
		const std::string from = "\nUpdateRate=100\n";
		edited.replace(edited.find(from), from.size(), "\nUpdateRate=110\n");
		std::ofstream(path, std::ios::binary) << edited;
	}
	platform::host::RemasterSettings remaster{};
	remaster.fullscreen = true;
	remaster.scale = 2.0;
	remaster.filter = platform::host::ScaleFilter::linear;
	remaster.skip_intro = false;
	CHECK(platform::host::save_remaster_settings(remaster));
	CHECK(c.fullscreen);
	CHECK(c.scale == 2.0);
	CHECK(c.filter == platform::host::ScaleFilter::linear);
	CHECK(!c.skip_intro);
	const std::string updated = contents(path);
	CHECK(updated.find("\nFullscreen=1\n") != std::string::npos);
	CHECK(updated.find("\nScale=2\n") != std::string::npos);
	CHECK(updated.find("\nFilter=linear\n") != std::string::npos);
	CHECK(updated.find("\nSkipIntro=0\n") != std::string::npos);
	CHECK(updated.find("\nUpdateRate=110\n") != std::string::npos);

	// An unchanged size leaves the file alone.
	std::ofstream(path, std::ios::binary) << "[Window]\nWidth=1280\nHeight=800\n";
	platform::host::save_window_size(1280, 800);
	CHECK(contents(path) == "[Window]\nWidth=1280\nHeight=800\n");

	fs::remove_all(root);
	if (g_fail) std::printf("%d check(s) failed\n", g_fail);
	else std::printf("config: all checks passed\n");
	return g_fail ? 1 : 0;
}
