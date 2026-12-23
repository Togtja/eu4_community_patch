#include "core/CompanionMod.h"

#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <optional>

#include "core/Log.h"

namespace eu4cp::companion {
namespace {

namespace fs = std::filesystem;

std::optional<std::string> Read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

fs::path FromUtf8(const std::string& text) {
    return {std::u8string(text.begin(), text.end())};
}

std::string_view Trim(std::string_view s) {
    const auto from = s.find_first_not_of(" \t\r");
    return from == std::string_view::npos ? std::string_view{} : s.substr(from, s.find_last_not_of(" \t\r") - from + 1);
}

// "key = value" of a line-based file; empty if it has none.
std::string LineValue(std::string_view text, std::string_view key) {
    while (!text.empty()) {
        const auto end              = text.find('\n');
        const std::string_view line = text.substr(0, end);
        const auto equals           = line.find('=');
        if (equals != std::string_view::npos && Trim(line.substr(0, equals)) == key)
            return std::string(Trim(line.substr(equals + 1)));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    }
    return {};
}

std::optional<std::array<int, 3>> ParseVersion(std::string_view text) {
    std::array<int, 3> parts{};
    for (int& part : parts) {
        const auto [next, error] = std::from_chars(text.data(), text.data() + text.size(), part);
        if (error != std::errc{} || part < 0)
            return std::nullopt;
        text.remove_prefix(size_t(next - text.data()));
        if (text.empty())
            return parts;
        if (text[0] != '.')
            return std::nullopt;
        text.remove_prefix(1);
    }
    return std::nullopt; // more than three parts
}

// Remembered between starts: the mod's descriptor as dlc_load.json names it ("mod/ugc_123.mod"); empty: never seen.
fs::path MemoryFile(const fs::path& dataDir) {
    return dataDir / "companion_mod.txt";
}
std::string Recall(const fs::path& dataDir) {
    return LineValue(Read(MemoryFile(dataDir)).value_or(""), "mod");
}
void Remember(const fs::path& dataDir, const std::string& mod) {
    std::ofstream out(MemoryFile(dataDir), std::ios::binary | std::ios::trunc);
    out << "# The companion mod was enabled once, so the patch runs only while it is. Delete this file to forget that,\n"
           "# or set follow_mod = 0 in eu4cp.ini.\n"
        << "mod = " << mod << '\n';
    if (!out.flush())
        log::Warn("companion mod: cannot write {}", MemoryFile(dataDir).string());
}

// The enabled mods' descriptors, as dlc_load.json and the command line name them.
std::vector<std::string> Enabled(const fs::path& userDir, const std::vector<std::string>& commandLine) {
    std::vector<std::string> enabled = EnabledMods(Read(userDir / "dlc_load.json").value_or(""));
    for (const std::string& argument : commandLine)
        if (argument.starts_with("-mod="))
            enabled.push_back(argument.substr(5));
    return enabled;
}
// A mod's folder; empty if its descriptor cannot be read or names none.
fs::path Folder(const fs::path& userDir, const std::string& entry) {
    const auto descriptor = Read(userDir / FromUtf8(entry));
    const fs::path folder = descriptor ? FromUtf8(DescriptorValue(*descriptor, "path")) : fs::path{};
    return folder.empty() ? folder : userDir / folder;
}

std::string& Newer() { // made on first use: no dynamic initialisers in this library
    static std::string version;
    return version;
}

} // namespace

std::vector<std::string> EnabledMods(std::string_view json) {
    std::vector<std::string> mods;
    const auto key = json.find("\"enabled_mods\"");
    auto at        = key == std::string_view::npos ? key : json.find('[', key);
    if (at == std::string_view::npos)
        return mods;
    for (++at; at < json.size() && json[at] != ']'; ++at) {
        if (json[at] != '"')
            continue;
        std::string name;
        for (++at; at < json.size() && json[at] != '"'; ++at) {
            if (json[at] == '\\' && at + 1 < json.size())
                ++at; // "\/", "\\" and "\"": the only escapes a file name needs
            name += json[at];
        }
        mods.push_back(std::move(name));
    }
    return mods;
}

std::string DescriptorValue(std::string_view descriptor, std::string_view key) {
    std::string value = LineValue(descriptor, key);
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size() - 2);
    return value;
}

bool Older(std::string_view a, std::string_view b) {
    const auto left = ParseVersion(a), right = ParseVersion(b);
    return left && right && *left < *right;
}

std::vector<fs::path> EnabledFolders(const fs::path& userDir, const std::vector<std::string>& commandLine) {
    std::vector<fs::path> folders;
    for (const std::string& entry : Enabled(userDir, commandLine))
        if (fs::path folder = Folder(userDir, entry); !folder.empty())
            folders.push_back(std::move(folder));
    return folders;
}

Mod Look(const fs::path& userDir, const std::vector<std::string>& commandLine, const fs::path& dataDir) {
    std::string known = Recall(dataDir);
    Mod mod;
    for (const std::string& entry : Enabled(userDir, commandLine)) {
        const fs::path folder = Folder(userDir, entry);
        const auto release    = folder.empty() ? std::nullopt : Read(folder / "eu4cp" / "release.txt");
        // The mod seen before counts as enabled even if its files cannot be read now (Steam is updating it).
        if (!release && entry != known)
            continue;
        mod.enabled = true;
        if (release) {
            mod.newest = LineValue(*release, "version");
            mod.folder = folder;
        }
        if (known != entry) {
            known = entry;
            Remember(dataDir, known);
        }
        break;
    }
    mod.seen = !known.empty();
    return mod;
}

bool WriteCover(const Mod& mod, const fs::path& cover) {
    const fs::path notice = fs::path("interface") / "00_eu4cp_not_running.gui";
    std::error_code ec;
    if (mod.folder.empty() || !fs::exists(mod.folder / notice, ec))
        return false;
    fs::create_directories((cover / notice).parent_path(), ec);
    std::ofstream out(cover / notice, std::ios::binary | std::ios::trunc);
    out << "guiTypes = {\n}\n";
    return bool(out.flush());
}

const std::string& NewerVersion() {
    return Newer();
}
void SetNewerVersion(std::string version) {
    Newer() = std::move(version);
}

} // namespace eu4cp::companion
