#include "profile.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <time.h>
#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace platform::host::profile {
namespace {
#ifdef __linux__
const char* const out = std::getenv("CIV3R_NATIVE_PROFILE");
#endif
struct Row { uint64_t calls = 0, cpu_ns = 0; };
thread_local std::array<Row, static_cast<size_t>(Phase::Count)> rows;
#ifdef __linux__
constexpr const char* names[] = {"startup-to-script-init", "script-wait", "script-input", "memory-hash", "value-hash", "screen-hash", "host-presentation", "audio-mix"};
#endif

void add(Phase phase, uint64_t ns) {
	Row& r = rows[static_cast<size_t>(phase)];
	++r.calls; r.cpu_ns += ns;
}
}

uint64_t stamp() {
#ifdef __linux__
	if (out) {
		timespec t{};
		if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) std::abort();
		return static_cast<uint64_t>(t.tv_sec) * 1000000000 + static_cast<uint64_t>(t.tv_nsec);
	}
#endif
	return 0;
}

void interval(Phase phase, uint64_t start) {
	if (!start) return;
	const uint64_t end = stamp();
	if (end >= start) add(phase, end - start);
}

thread_local Span* Span::current_ = nullptr;
Span::Span(Phase phase) : phase_(phase), start_(stamp()), children_(0), parent_(nullptr) {
	if (start_) { parent_ = current_; current_ = this; }
}
Span::~Span() {
	if (!start_) return;
	const uint64_t elapsed = stamp() - start_;
	current_ = parent_;
	if (parent_) parent_->children_ += elapsed;
	add(phase_, elapsed - children_);
}

void write() {
#ifdef __linux__
	if (!out) return;
	std::filesystem::create_directories(out);
	const auto path = std::filesystem::path(out) / ("game-" + std::to_string(getpid()) + ".tsv");
	std::FILE* f = std::fopen(path.c_str(), "w");
	if (!f) std::abort();
	std::fprintf(f, "phase\tcalls\tcpu_ns\taccounting\n");
	for (size_t k = 0; k < rows.size(); ++k)
		std::fprintf(f, "%s\t%llu\t%llu\t%s\n", names[k], static_cast<unsigned long long>(rows[k].calls), static_cast<unsigned long long>(rows[k].cpu_ns), k <= static_cast<size_t>(Phase::Input) ? "inclusive script interval" : "exclusive nested span");
	rusage usage{};
	if (getrusage(RUSAGE_SELF, &usage) != 0) std::abort();
	std::fprintf(f, "resources\tuser_us=%lld\tsystem_us=%lld\tpeak_rss_kib=%ld minor_faults=%ld major_faults=%ld\n",
	             usage.ru_utime.tv_sec * 1000000LL + usage.ru_utime.tv_usec, usage.ru_stime.tv_sec * 1000000LL + usage.ru_stime.tv_usec, usage.ru_maxrss, usage.ru_minflt, usage.ru_majflt);
	if (std::fclose(f) != 0) std::abort();
#endif
}
}
