#pragma once

#include "platform/log.h"

namespace rc {
using platform::LogLevel;
using platform::LogSink;
using platform::fatal;
using platform::log;
using platform::log_enabled;
using platform::log_level;
using platform::set_log_level;
using platform::set_log_sink;
} // namespace rc

#define RC_TRACE PLATFORM_TRACE
#define RC_DEBUG PLATFORM_DEBUG
#define RC_INFO PLATFORM_INFO
#define RC_WARN PLATFORM_WARN
#define RC_ERROR PLATFORM_ERROR
