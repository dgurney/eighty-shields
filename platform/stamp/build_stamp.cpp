#include "build_stamp.h"

#include "build_version.h"
#include "net_identity.h"

namespace platform::build_stamp {

std::string_view commit_hash() {
	return platform::version::detail::commit_hash;
}

std::string_view inputs_key() {
	return platform::net::identity_of_build::inputs_key;
}

} // namespace platform::build_stamp
