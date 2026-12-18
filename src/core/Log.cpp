#include "core/Log.h"
#include "platform/Platform.h"

#include <cstdio>
#include <ctime>
#include <mutex>
#include <system_error>

namespace eu4cp::log {
namespace {

constexpr std::uintmax_t kRotateBytes = 4u << 20;

std::mutex g_mutex;
std::FILE* g_file = nullptr;

const char* LevelTag(Level level) {
    switch (level) {
        case Level::Warn: return "WARN ";
        case Level::Error: return "ERROR";
        default: return "INFO ";
    }
}

} // namespace

bool Open(const std::filesystem::path& file) {
    std::scoped_lock lock(g_mutex);
    if (g_file)
        return true;
    std::error_code ec;
    if (std::filesystem::file_size(file, ec) > kRotateBytes && !ec) {
        auto old = file;
        old += ".old";
        std::filesystem::rename(file, old, ec);
    }
    g_file = platform::OpenFile(file, "ab");
    return g_file != nullptr;
}

void Write(Level level, std::string_view message) {
    // localtime_r rather than std::chrono::current_zone: the tz database may be missing in Steam's runtime.
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tm);
    const std::string line = std::format("{} {} {}\n", stamp, LevelTag(level), message);
    std::scoped_lock lock(g_mutex);
    if (g_file) {
        std::fwrite(line.data(), 1, line.size(), g_file);
        std::fflush(g_file);
    }
    else {
        std::fwrite(line.data(), 1, line.size(), stderr);
    }
}

} // namespace eu4cp::log
