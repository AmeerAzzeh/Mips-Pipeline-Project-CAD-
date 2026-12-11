// Word-addressable data memory with byte addresses (big picture: MIPS lw/sw).
// Accesses must be word aligned and inside the configured size.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mips {

class Memory {
public:
    explicit Memory(uint32_t sizeBytes = 1024);
    uint32_t sizeBytes() const { return static_cast<uint32_t>(words_.size() * 4); }
    uint32_t wordCount() const { return static_cast<uint32_t>(words_.size()); }

    // Returns an empty string when the address is valid, otherwise an error.
    std::string check(int64_t address) const;
    int32_t load(uint32_t address) const { return words_[address / 4]; }
    void store(uint32_t address, int32_t value) { words_[address / 4] = value; }
    int32_t wordAt(uint32_t index) const { return words_[index]; }

private:
    std::vector<int32_t> words_;
};

}  // namespace mips
