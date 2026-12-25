#include "log.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <map>
#include <mutex>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace mimea {

double cpu_ms() {
#ifdef _WIN32  // clock() is wall time there
    FILETIME created, ended, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user);
    auto ms = [](const FILETIME& f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e4; };
    return ms(kernel) + ms(user);
#else
    return 1000.0 * double(std::clock()) / CLOCKS_PER_SEC;
#endif
}

namespace {
struct State {
    std::mutex mu;
    std::atomic<int> level{int(LogLevel::Warn)};
    bool to_stderr = true;
    FILE* file = nullptr;
    std::map<int, LogSink> sinks;
    int next_id = 1;
};
State& state() {
    static State s;  // function-local: safe initialisation order
    return s;
}
}  // namespace

void set_log_level(LogLevel l) { state().level = int(l); }
LogLevel log_level() { return LogLevel(state().level.load()); }
void set_log_stderr(bool on) {
    std::lock_guard<std::mutex> g(state().mu);
    state().to_stderr = on;
}
bool set_log_file(const std::string& path, std::string& err) {
    State& s = state();
    std::lock_guard<std::mutex> g(s.mu);
    if (s.file) std::fclose(s.file), s.file = nullptr;
    if (path.empty()) return true;
    s.file = std::fopen(path.c_str(), "ab");
    if (!s.file) return err = "cannot open log file " + path, false;
    return true;
}
int add_log_sink(LogSink sink) {
    std::lock_guard<std::mutex> g(state().mu);
    const int id = state().next_id++;
    state().sinks[id] = std::move(sink);
    return id;
}
void remove_log_sink(int id) {
    std::lock_guard<std::mutex> g(state().mu);
    state().sinks.erase(id);
}
const char* log_level_name(LogLevel l) {
    static const char* names[] = {"trace", "debug", "info", "warn", "error", "off"};
    return names[int(l)];
}
bool parse_log_level(std::string_view n, LogLevel& out) {
    for (int i = 0; i <= int(LogLevel::Off); ++i)
        if (n == log_level_name(LogLevel(i))) return out = LogLevel(i), true;
    return false;
}

void log(LogLevel level, const char* fmt, ...) {
    State& s = state();
    if (int(level) < s.level.load() || level == LogLevel::Off) return;
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    const int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char line[2200];
    std::snprintf(line, sizeof line, "%02d:%02d:%02d.%03d %-5s %s", tm.tm_hour, tm.tm_min, tm.tm_sec, ms, log_level_name(level), msg);
    std::lock_guard<std::mutex> g(s.mu);
    if (s.to_stderr) std::fprintf(stderr, "%s\n", line);
    if (s.file) std::fprintf(s.file, "%s\n", line), std::fflush(s.file);
    for (auto& [id, sink] : s.sinks) sink(level, line);
}

}  // namespace mimea
