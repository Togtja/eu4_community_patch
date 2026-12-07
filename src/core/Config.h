#pragma once
// eu4cp.ini: "[section]" headers, "key = value" lines, ';' or '#' comments.
// Every key is declared with a default first; keys missing from the file are appended with their default and
// comment, so the file documents itself and a new version's settings show up without overwriting the user's.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace eu4cp {

class Config {
 public:
  void Declare(const std::string& section, const std::string& key, const std::string& defaultValue,
               const std::string& comment);

  // Parses the file (if it exists) and appends declared keys it lacks. Returns false only on a write error.
  bool LoadAndComplete(const std::filesystem::path& file);
  // Parses text only (used by tests and LoadAndComplete).
  void Parse(const std::string& text);

  std::string GetString(const std::string& section, const std::string& key) const;
  bool GetBool(const std::string& section, const std::string& key) const;
  long GetInt(const std::string& section, const std::string& key) const;
  double GetDouble(const std::string& section, const std::string& key) const;

 private:
  struct Declared {
    std::string section, key, defaultValue, comment;
  };
  static std::string Id(const std::string& section, const std::string& key);

  std::vector<Declared> declared_;
  std::map<std::string, std::string> values_;  // "section.key" -> value as written in the file
};

}  // namespace eu4cp
