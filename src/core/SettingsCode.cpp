#include "core/SettingsCode.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>

namespace eu4cp::code {
namespace {

// The position in a list is the switch's bit, the first one the lowest. Never reorder or remove, only add at the end:
// the place of a patch that is gone stays, with its old name.
constexpr const char* kMultiplayer[] = {
    "enabled",
    "fix_support_independence_crash",
    "diplomacy_change_monthly",
    "monthly_skip_dead_tags",
    "estates_monthly_validity",
    "tradition_refresh",
};
// Those that are on by default first: the high bits make the code longer.
constexpr const char* kPatches[] = {
    "speed5_frame_interval",
    "modifiers_fast",
    "zip_libdeflate",
    "music_parallel",
    "trigger_ranks",
    "save_compress",
    "save_numbers",
    "fix_reset_leaks",
    "fix_subject_modifier_leak",
    "fix_support_independence_crash",
    "menu_intro",
    "update_notice",
    "join_settings",
    "menu_no_restart",
    // off by default
    "diplomacy_change_monthly",
    "monthly_skip_dead_tags",
    "estates_monthly_validity",
    "tradition_refresh",
    "measure",
    // later than 0.1.1
    "sharp_text",
    "ui_scale",
    "tall_windows",
    "sharp_pictures",
    "choose_screen",
    "choose_font",
};
// Only on one system: the last character before the dash.
constexpr const char* kOneSystem[] = {
    "borderless_fullscreen", // Linux
};
constexpr std::string_view kDigits = "0123456789abcdefghjkmnpqrstvwxyz";
constexpr unsigned kBits           = 5; // per character
static_assert(kDigits.size() == 1u << kBits && std::size(kOneSystem) <= kBits);

// Nothing for 0.
std::string Write(uint64_t bits) {
    std::string text;
    for (; bits != 0; bits >>= kBits)
        text.insert(text.begin(), kDigits[bits & (kDigits.size() - 1)]);
    return text;
}

std::optional<uint64_t> Read(std::string_view text) {
    uint64_t bits = 0;
    for (const char c : text) {
        const size_t digit = kDigits.find(c);
        if (digit == std::string_view::npos || bits >> (64 - kBits))
            return std::nullopt;
        bits = bits << kBits | digit;
    }
    return bits;
}

// Without spaces, in lower case, with the characters meant.
std::string Plain(std::string_view text) {
    std::string plain;
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
        plain += c == 'o' ? '0' : c == 'i' || c == 'l' ? '1' : c;
    }
    return plain;
}

uint64_t Bits(const char* section, std::span<const char* const> keys, const IsOn& on) {
    uint64_t bits = 0;
    for (size_t i = 0; i < keys.size(); ++i)
        bits |= uint64_t(on(section, keys[i])) << i;
    return bits;
}

// False if the text is not a number or a switch is on that this version does not know.
bool Add(std::vector<SettingValue>& out, const char* section, std::span<const char* const> keys, std::string_view text) {
    const auto bits = Read(text);
    if (!bits || *bits >> keys.size())
        return false;
    out.reserve(out.size() + keys.size());
    for (size_t i = 0; i < keys.size(); ++i)
        out.push_back({section, keys[i], (*bits >> i & 1) != 0 ? "1" : "0"});
    return true;
}

} // namespace

std::string Everything(const IsOn& on) {
    return Write(Bits("patches", kPatches, on)) + kDigits[Bits("patches", kOneSystem, on)] + "-" + Multiplayer(on);
}

std::string Multiplayer(const IsOn& on) {
    const std::string code = Write(Bits("multiplayer", kMultiplayer, on));
    return code.empty() ? "0" : code;
}

std::optional<std::vector<SettingValue>> ParseEverything(std::string_view text) {
    const std::string code = Plain(text);
    const size_t dash      = code.find('-');
    if (dash == std::string::npos || dash == 0 || dash + 1 == code.size())
        return std::nullopt;
    const std::string_view all = code;
    std::vector<SettingValue> values;
    if (!Add(values, "patches", kPatches, all.substr(0, dash - 1)) ||
        !Add(values, "patches", kOneSystem, all.substr(dash - 1, 1)) ||
        !Add(values, "multiplayer", kMultiplayer, all.substr(dash + 1)))
        return std::nullopt;
    return values;
}

std::optional<std::vector<SettingValue>> ParseMultiplayer(std::string_view text) {
    if (text.contains('-')) {
        auto values = ParseEverything(text);
        if (values)
            std::erase_if(*values, [](const SettingValue& v) { return v.section != "multiplayer"; });
        return values;
    }
    const std::string code = Plain(text);
    std::vector<SettingValue> values;
    if (code.empty() || !Add(values, "multiplayer", kMultiplayer, code))
        return std::nullopt;
    return values;
}

bool OnlyElsewhere([[maybe_unused]] const std::string& key) {
#ifdef _WIN32
    return key == "borderless_fullscreen";
#else
    return false;
#endif
}

bool Has(const std::string& section, const std::string& key) {
    const auto in = [&key](std::span<const char* const> keys) {
        return std::ranges::find(keys, key) != keys.end();
    };
    return section == "multiplayer" ? in(kMultiplayer) : in(kPatches) || in(kOneSystem);
}

} // namespace eu4cp::code
