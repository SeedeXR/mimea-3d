// Thread-safe logging: levels, stderr / file / callback sinks. Used by the core, CLI and studio.
#pragma once
#include <functional>
#include <string>
#include <string_view>

namespace mimea {

enum class LogLevel { Trace = 0, Debug, Info, Warn, Error, Off };
using LogSink = std::function<void(LogLevel, const std::string& line)>;

void set_log_level(LogLevel level);
LogLevel log_level();
void set_log_stderr(bool enabled);                                // default: on
bool set_log_file(const std::string& path, std::string& err);    // "" closes the file
int add_log_sink(LogSink sink);                                   // returns an id for remove_log_sink
void remove_log_sink(int id);
const char* log_level_name(LogLevel level);
bool parse_log_level(std::string_view name, LogLevel& out);      // trace|debug|info|warn|error|off

// CPU time this process has used, in ms: time budgets measured with it do not fail because other programs are busy.
double cpu_ms();

#if defined(__GNUC__) || defined(__clang__)
void log(LogLevel level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#else
void log(LogLevel level, const char* fmt, ...);
#endif

}  // namespace mimea

#define MIMEA_LOG_DEBUG(...) ::mimea::log(::mimea::LogLevel::Debug, __VA_ARGS__)
#define MIMEA_LOG_INFO(...) ::mimea::log(::mimea::LogLevel::Info, __VA_ARGS__)
#define MIMEA_LOG_WARN(...) ::mimea::log(::mimea::LogLevel::Warn, __VA_ARGS__)
#define MIMEA_LOG_ERROR(...) ::mimea::log(::mimea::LogLevel::Error, __VA_ARGS__)
