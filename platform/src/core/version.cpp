#include "platform/version.h"

#include "build_stamp.h"
#include "platform/clock.h"

#include <string>

namespace platform::version {

std::string_view commit_hash() {
	return build_stamp::commit_hash();
}

std::string_view title_suffix() {
	if (platform::clock::deterministic()) return {};
	static const std::string suffix = std::string(" (remaster ") + std::string(build_stamp::commit_hash()) + ")";
	return suffix;
}

} // namespace platform::version
