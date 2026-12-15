///
/// @file    log.cpp
/// @brief   Log output through a replaceable handler.
///

#include "core/log.hpp"

#include <atomic>
#include <cstdio>

namespace rexapis::log {

namespace {

///
/// @brief   Get the name of a log level.
///
/// @param[in]     level      A log level value.
///
/// @return  The level name, or "UNKNOWN".
///
const char* LevelName(int level) {
    switch (static_cast<Level>(level)) {
        case Level::kDebug: {
            return "DEBUG";
        }
        case Level::kInfo: {
            return "INFO";
        }
        case Level::kNotice: {
            return "NOTICE";
        }
        case Level::kWarning: {
            return "WARNING";
        }
        case Level::kError: {
            return "ERROR";
        }
        case Level::kFatal: {
            return "FATAL";
        }
    }
    return "UNKNOWN";
}

///
/// @brief   Default handler writing one line to stderr.
///
/// @param[in]     level      A log level value.
/// @param[in]     file       A source file name.
/// @param[in]     line       A source line.
/// @param[in]     func       A function name.
/// @param[in]     msg        A message.
///
void StderrHandler(int level, const char* file, int line, const char* func, const char* msg) {
    std::fprintf(stderr, "[%s] %s:%d %s: %s\n", LevelName(level), file, line, func, msg);
}

/// @brief   Current handler.
std::atomic<Handler> g_handler{StderrHandler};

}  // namespace

void SetHandler(Handler handler) {
    g_handler.store(handler != nullptr ? handler : StderrHandler);
}

void Emit(Level level, const char* file, int line, const char* func, const std::string& msg) noexcept {
    try {
        g_handler.load()(static_cast<int>(level), file, line, func, msg.c_str());
    } catch (...) {
        // Logging must not affect the caller
    }
}

}  // namespace rexapis::log
