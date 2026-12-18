#include "core/Config.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <ranges>
#include <sstream>
#include <system_error>

#include "core/Log.h"

namespace eu4cp {
namespace {

std::string Trim(std::string_view s) {
    const auto notSpace = [](unsigned char c) {
        return !std::isspace(c);
    };
    const auto b = std::ranges::find_if(s, notSpace);
    const auto e = std::ranges::find_if(std::views::reverse(s), notSpace).base();
    return b < e ? std::string(b, e) : std::string();
}

std::string Lower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

// "; " + text, wrapped at word boundaries to about 100 columns.
void WriteComment(std::ostringstream& out, const std::string& text) {
    constexpr size_t kWidth = 98;
    std::istringstream words(text);
    std::string word, line;
    while (words >> word) {
        if (!line.empty() && line.size() + 1 + word.size() > kWidth) {
            out << "; " << line << '\n';
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
    }
    if (!line.empty())
        out << "; " << line << '\n';
}

constexpr const char* kHeader =
    "EU4 Community Patch settings, read when the game starts. 1 = on, 0 = off. "
    "The patch rewrites this file in this layout when the game starts: values you set are kept, comments you add "
    "are not. Delete a line to get its default back.";

} // namespace

std::string Config::Id(const std::string& section, const std::string& key) {
    return Lower(section) + "." + Lower(key);
}

Config::Declared* Config::Find(const std::string& section, const std::string& key) {
    for (auto& d : declared_)
        if (Id(d.section, d.key) == Id(section, key))
            return &d;
    return nullptr;
}

void Config::Declare(const std::string& section,
                     const std::string& key,
                     const std::string& defaultValue,
                     const std::string& comment) {
    if (Find(section, key))
        return;
    declared_.push_back({section, key, defaultValue, comment, section, key});
}

void Config::Place(const std::string& section,
                   const std::string& key,
                   const std::string& fileSection,
                   const std::string& fileKey) {
    if (Declared* d = Find(section, key)) {
        d->fileSection = fileSection;
        d->fileKey     = fileKey;
    }
}

void Config::PlaceSection(const std::string& section, const std::string& fileSection, const std::string& keyPrefix) {
    for (auto& d : declared_) {
        if (Lower(d.section) != Lower(section))
            continue;
        d.fileSection = fileSection;
        d.fileKey     = keyPrefix + d.key;
    }
}

void Config::DescribeSection(const std::string& fileSection, const std::string& comment) {
    for (auto& [name, text] : sections_)
        if (Lower(name) == Lower(fileSection))
            return void(text = comment);
    sections_.emplace_back(fileSection, comment);
}

void Config::Parse(const std::string& text) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        // A comment starts at ';' or '#' anywhere on the line (values never contain them).
        if (auto c = line.find_first_of(";#"); c != std::string::npos)
            line.erase(c);
        line = Trim(line);
        if (line.empty())
            continue;
        if (line.front() == '[' && line.back() == ']') {
            section = Trim(std::string_view(line).substr(1, line.size() - 2));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        raw_.push_back({section, Trim(std::string_view(line).substr(0, eq)), Trim(std::string_view(line).substr(eq + 1))});
    }

    // The last match in the file wins, as a reader going top to bottom would expect.
    const auto lookup = [&](auto&& match) -> Raw* {
        for (auto it = raw_.rbegin(); it != raw_.rend(); ++it)
            if (match(*it))
                return &*it;
        return nullptr;
    };
    for (const Declared& d : declared_) {
        Raw* r = lookup([&](const Raw& x) { return Id(x.section, x.key) == Id(d.fileSection, d.fileKey); });
        if (!r)
            r = lookup([&](const Raw& x) { return Lower(x.key) == Lower(d.fileKey); }); // moved topic
        if (!r)
            r = lookup([&](const Raw& x) { return Id(x.section, x.key) == Id(d.section, d.key); }); // 0.1 layout
        if (!r)
            continue;
        // Every copy of this setting is consumed, not only the one used: the old layout repeated [patches].
        for (Raw& x : raw_)
            if (Lower(x.key) == Lower(r->key) && Lower(x.section) == Lower(r->section))
                x.used = true;
        values_[Id(d.section, d.key)] = r->value;
    }
}

std::string Config::Render() const {
    // File sections in described order, then any others in declaration order.
    std::vector<std::string> order;
    order.reserve(sections_.size() + declared_.size());
    for (const auto& [name, text] : sections_)
        order.push_back(name);
    for (const auto& d : declared_)
        if (std::ranges::none_of(order, [&](const std::string& s) { return Lower(s) == Lower(d.fileSection); }))
            order.push_back(d.fileSection);

    std::ostringstream out;
    WriteComment(out, kHeader);
    for (const std::string& section : order) {
        std::vector<const Declared*> keys;
        for (const auto& d : declared_)
            if (Lower(d.fileSection) == Lower(section))
                keys.push_back(&d);
        if (keys.empty())
            continue;
        out << "\n[" << section << "]\n";
        for (const auto& [name, text] : sections_)
            if (Lower(name) == Lower(section) && !text.empty())
                WriteComment(out, text), out << '\n';
        bool first = true;
        for (const Declared* d : keys) {
            // A blank line before each top-level setting (a patch's switch); its options follow it directly.
            if (!first && d->fileKey.find('.') == std::string::npos)
                out << '\n';
            first = false;
            if (!d->comment.empty())
                WriteComment(out, d->comment);
            out << d->fileKey << " = " << GetString(d->section, d->key) << '\n';
        }
    }

    bool unknownHeader = false;
    for (const Raw& r : raw_) {
        if (r.used)
            continue;
        if (!unknownHeader) {
            out << "\n; Not used by this version of the patch (kept for reference):\n";
            unknownHeader = true;
        }
        out << "; [" << r.section << "] " << r.key << " = " << r.value << '\n';
    }
    return out.str();
}

bool Config::LoadAndWrite(const std::filesystem::path& file) {
    std::string text;
    if (std::ifstream in(file, std::ios::binary); in) {
        std::ostringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    Parse(text);
    if (Render() == text)
        return true;
    if (!Write(file))
        return false;
    log::Info("config: {} {}", text.empty() ? "wrote" : "updated the layout or settings of", file.string());
    return true;
}

bool Config::Write(const std::filesystem::path& file) const {
    // Written next to it and renamed over it: a crash mid-write leaves the old file, not half of the new one.
    const auto tmp = std::filesystem::path(file).concat(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out || !(out << Render()) || !out.flush()) {
            log::Warn("config: cannot write {}", tmp.string());
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        log::Warn("config: cannot replace {}: {}", file.string(), ec.message());
        return false;
    }
    return true;
}

bool Config::Set(const std::string& section, const std::string& key, const std::string& value) {
    if (!Find(section, key))
        return false;
    values_[Id(section, key)] = value;
    return true;
}

std::string Config::GetString(const std::string& section, const std::string& key) const {
    if (auto it = values_.find(Id(section, key)); it != values_.end())
        return it->second;
    for (const auto& d : declared_)
        if (Id(d.section, d.key) == Id(section, key))
            return d.defaultValue;
    return {};
}

bool Config::GetBool(const std::string& section, const std::string& key) const {
    const std::string v = Lower(GetString(section, key));
    return v == "1" || v == "true" || v == "yes" || v == "on";
}

// A number the whole text of which does not parse (e.g. "0,5" for 0.5) gives the default, with a warning.
template<class T>
T Config::GetNumber(const std::string& section, const std::string& key) const {
    const auto parse = [](const std::string& v, T& out) {
        const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
        return ec == std::errc() && end == v.data() + v.size();
    };
    const std::string v = GetString(section, key);
    T out{};
    if (parse(v, out))
        return out;
    std::string fallback;
    for (const auto& d : declared_)
        if (Id(d.section, d.key) == Id(section, key))
            fallback = d.defaultValue;
    log::Warn("config: {}.{} = \"{}\" is not a number; using the default {}", section, key, v, fallback);
    out = T{};
    parse(fallback, out);
    return out;
}

long Config::GetInt(const std::string& section, const std::string& key) const {
    return GetNumber<long>(section, key);
}

double Config::GetDouble(const std::string& section, const std::string& key) const {
    return GetNumber<double>(section, key);
}

} // namespace eu4cp
