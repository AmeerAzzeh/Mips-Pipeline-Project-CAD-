// 32 general-purpose MIPS registers. $zero is hard-wired to 0.
#pragma once
#include <array>
#include <cstdint>

namespace mips {

class RegisterFile {
public:
    RegisterFile() { regs_.fill(0); }
    int32_t read(int r) const { return (r <= 0 || r > 31) ? 0 : regs_[r]; }
    // Returns false when the write was discarded (register 0).
    bool write(int r, int32_t value);
    void reset() { regs_.fill(0); }
    const std::array<int32_t, 32>& values() const { return regs_; }

private:
    std::array<int32_t, 32> regs_;
};

}  // namespace mips
