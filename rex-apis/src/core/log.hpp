#ifndef REXAPIS_CORE_LOG_HPP_
#define REXAPIS_CORE_LOG_HPP_

///
/// @file    log.hpp
/// @brief   Log output through a replaceable handler.
///
/// @details The default handler writes every level to stderr.
///

#include <string>

namespace rexapis::log {

///
/// @brief   Log levels; values match REXAPIS_LOG_LEVEL_* and sqc_log_level_t.
///
enum class Level {
    kDebug = 1,     ///< Debug.
    kInfo,          ///< Informative.
    kNotice,        ///< Notice.
    kWarning,       ///< Warning.
    kError,         ///< Error.
    kFatal,         ///< Fatal.
};

/// @brief   Log handler; same signature as rexapis_log_handler_t.
using Handler = void (*)(int level, const char* file, int line, const char* func, const char* msg);

///
/// @brief   Set the log handler.
///
/// @param[in]     handler    A handler, or nullptr for the default (stderr).
///
void SetHandler(Handler handler);

///
/// @brief   Emit a log message to the current handler.
///
/// @param[in]     level      A log level.
/// @param[in]     file       A source file name.
/// @param[in]     line       A source line.
/// @param[in]     func       A function name.
/// @param[in]     msg        A message without trailing newline.
///
/// @details Never throws.
///
void Emit(Level level, const char* file, int line, const char* func, const std::string& msg) noexcept;

}  // namespace rexapis::log

/// @brief   Emit a debug message.
#define REXAPIS_LOG_DEBUG(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kDebug, __FILE__, __LINE__, __func__, (msg))
/// @brief   Emit an informative message.
#define REXAPIS_LOG_INFO(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kInfo, __FILE__, __LINE__, __func__, (msg))
/// @brief   Emit a notice message.
#define REXAPIS_LOG_NOTICE(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kNotice, __FILE__, __LINE__, __func__, (msg))
/// @brief   Emit a warning message.
#define REXAPIS_LOG_WARNING(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kWarning, __FILE__, __LINE__, __func__, (msg))
/// @brief   Emit an error message.
#define REXAPIS_LOG_ERROR(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kError, __FILE__, __LINE__, __func__, (msg))
/// @brief   Emit a fatal message.
#define REXAPIS_LOG_FATAL(msg) \
    ::rexapis::log::Emit(::rexapis::log::Level::kFatal, __FILE__, __LINE__, __func__, (msg))

#endif // REXAPIS_CORE_LOG_HPP_
