#include "core/Config.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <set>
#include <sstream>

#include "core/Log.h"

namespace eu4cp {
namespace {

std::string Trim(std::string_view s) {
  const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  const auto b = std::find_if(s.begin(), s.end(), notSpace);
  const auto e = std::find_if(s.rbegin(), s.rend(), notSpace).base();
  return b < e ? std::string(b, e) : std::string();
}

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

}  // namespace

std::string Config::Id(const std::string& section, const std::string& key) {
  return Lower(section) + "." + Lower(key);
}

void Config::Declare(const std::string& section, const std::string& key, const std::string& defaultValue,
                     const std::string& comment) {
  for (const auto& d : declared_)
    if (Id(d.section, d.key) == Id(section, key)) return;
  declared_.push_back({section, key, defaultValue, comment});
}

void Config::Parse(const std::string& text) {
  std::istringstream in(text);
  std::string line, section;
  while (std::getline(in, line)) {
    // A comment starts at ';' or '#' anywhere on the line (values never contain them).
    if (auto c = line.find_first_of(";#"); c != std::string::npos) line.erase(c);
    line = Trim(line);
    if (line.empty()) continue;
    if (line.front() == '[' && line.back() == ']') {
      section = Trim(std::string_view(line).substr(1, line.size() - 2));
      continue;
    }
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    values_[Id(section, Trim(std::string_view(line).substr(0, eq)))] = Trim(std::string_view(line).substr(eq + 1));
  }
}

bool Config::LoadAndComplete(const std::filesystem::path& file) {
  std::string text;
  if (std::ifstream in(file, std::ios::binary); in) {
    std::ostringstream ss;
    ss << in.rdbuf();
    text = ss.str();
  }
  const bool existed = !text.empty();
  Parse(text);

  // Group missing keys by section, keeping declaration order.
  std::vector<std::string> sectionOrder;
  std::map<std::string, std::vector<const Declared*>> missing;
  for (const auto& d : declared_) {
    if (values_.count(Id(d.section, d.key))) continue;
    if (!missing.count(d.section)) sectionOrder.push_back(d.section);
    missing[d.section].push_back(&d);
  }
  if (missing.empty()) return true;

  std::ofstream out(file, std::ios::app | std::ios::binary);
  if (!out) {
    log::Warn("config: cannot write {}", file.string());
    return false;
  }
  if (!existed)
    out << "; EU4 Community Patch settings. Read when the game starts.\n"
           "; Missing keys are added with their defaults; delete a line to reset it.\n";
  else if (text.back() != '\n')
    out << '\n';
  for (const auto& section : sectionOrder) {
    // Always open a section header: appending after an existing file's last section must not land in it.
    out << "\n[" << section << "]\n";
    for (const Declared* d : missing[section]) {
      if (!d->comment.empty()) out << "; " << d->comment << '\n';
      out << d->key << " = " << d->defaultValue << '\n';
      values_[Id(d->section, d->key)] = d->defaultValue;
    }
  }
  log::Info("config: added {} missing key(s) to {}", [&] {
    size_t n = 0;
    for (auto& [s, v] : missing) n += v.size();
    return n;
  }(), file.string());
  return true;
}

std::string Config::GetString(const std::string& section, const std::string& key) const {
  if (auto it = values_.find(Id(section, key)); it != values_.end()) return it->second;
  for (const auto& d : declared_)
    if (Id(d.section, d.key) == Id(section, key)) return d.defaultValue;
  return {};
}

bool Config::GetBool(const std::string& section, const std::string& key) const {
  const std::string v = Lower(GetString(section, key));
  return v == "1" || v == "true" || v == "yes" || v == "on";
}

long Config::GetInt(const std::string& section, const std::string& key) const {
  const std::string v = GetString(section, key);
  long out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

double Config::GetDouble(const std::string& section, const std::string& key) const {
  const std::string v = GetString(section, key);
  double out = 0;
  std::from_chars(v.data(), v.data() + v.size(), out);
  return out;
}

}  // namespace eu4cp
