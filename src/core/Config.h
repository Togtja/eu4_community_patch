#pragma once
// eu4cp.ini: "[section]" headers, "key = value" lines, ';' or '#' comments.
//
// Code reads a setting by (section, key) - its id, e.g. ("patches", "music_parallel") or ("music_parallel", "verify").
// Where a setting is written in the file is separate: Place() / PlaceSection() put it under a topic section with a
// file key, e.g. [startup] music_parallel / music_parallel.verify, so every patch sits with its own options and related
// patches share a section. A setting not placed is written as [section] key.
//
// At start-up the file is read, every declared setting takes the user's value if the file has one (under its place,
// under the same file key in any section - a patch that moved topic - or under its id, the layout of 0.1), and the
// file is rewritten in the current layout when it differs: the user's values are kept, comments added by hand are
// not, settings this version does not know are kept as comments at the end.

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace eu4cp {

class Config {
public:
    void Declare(const std::string& section, const std::string& key, const std::string& defaultValue, const std::string& comment);
    // Writes a declared setting as [fileSection] fileKey.
    void Place(const std::string& section, const std::string& key, const std::string& fileSection, const std::string& fileKey);
    // Writes every declared setting of `section` as [fileSection] keyPrefix + key.
    void PlaceSection(const std::string& section, const std::string& fileSection, const std::string& keyPrefix);
    // The comment at the top of a file section, and the sections' order in the file (first described, first written).
    void DescribeSection(const std::string& fileSection, const std::string& comment);

    // Reads the file (if it exists), then rewrites it in the current layout if it differs. Returns false only on a
    // write error (the values read are used either way).
    bool LoadAndWrite(const std::filesystem::path& file);
    // Reads values from text and resolves the declared settings (used by tests and LoadAndWrite).
    void Parse(const std::string& text);
    // The file as LoadAndWrite would write it, with the current values.
    std::string Render() const;
    // Changes a declared setting's value (an undeclared one is ignored; returns false).
    bool Set(const std::string& section, const std::string& key, const std::string& value);
    // Writes Render() to the file (next to it, then renamed over it). Returns false on a write error.
    bool Write(const std::filesystem::path& file) const;

    std::string GetString(const std::string& section, const std::string& key) const;
    bool GetBool(const std::string& section, const std::string& key) const;
    long GetInt(const std::string& section, const std::string& key) const;
    double GetDouble(const std::string& section, const std::string& key) const;

private:
    template<class T>
    T GetNumber(const std::string& section, const std::string& key) const;
    struct Declared {
        std::string section, key, defaultValue, comment;
        std::string fileSection, fileKey; // where it is written
    };
    struct Raw {
        std::string section, key, value; // as written in the file
        bool used = false;
    };
    static std::string Id(const std::string& section, const std::string& key);
    Declared* Find(const std::string& section, const std::string& key);

    std::vector<Declared> declared_;
    std::vector<std::pair<std::string, std::string>> sections_; // file section -> comment, in file order
    std::vector<Raw> raw_;                                      // the file's settings, in file order
    std::map<std::string, std::string> values_;                 // id -> value
};

} // namespace eu4cp
