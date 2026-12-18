#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace eu4cp {

class Sha256 {
public:
    Sha256();
    void Update(const void* data, size_t size);
    std::array<uint8_t, 32> Final();
    static std::string Hex(const std::array<uint8_t, 32>& digest);

private:
    void Block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64]{};
    size_t bufLen_  = 0;
    uint64_t total_ = 0;
};

// Lower-case hex SHA-256 of a file, or nullopt if it cannot be read.
std::optional<std::string> Sha256File(const std::filesystem::path& file);

} // namespace eu4cp
