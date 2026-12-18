#pragma once
// Thread-safe log file. Appends across game restarts (the game re-executes itself on "return to menu"), rotating
// to <name>.old when the file grows past a limit.

#include <filesystem>
#include <format>
#include <string_view>

namespace eu4cp::log {

enum class Level { Info, Warn, Error };

// Returns false if the file cannot be opened; messages then go to stderr.
bool Open(const std::filesystem::path& file);
void Write(Level level, std::string_view message);

template<class... Args>
void Info(std::format_string<Args...> fmt, Args&&... args) {
    Write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}
template<class... Args>
void Warn(std::format_string<Args...> fmt, Args&&... args) {
    Write(Level::Warn, std::format(fmt, std::forward<Args>(args)...));
}
template<class... Args>
void Error(std::format_string<Args...> fmt, Args&&... args) {
    Write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace eu4cp::log
