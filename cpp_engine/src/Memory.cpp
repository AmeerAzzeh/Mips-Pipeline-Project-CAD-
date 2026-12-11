#include "Memory.h"

#include <sstream>

namespace mips {

Memory::Memory(uint32_t sizeBytes) : words_((sizeBytes + 3) / 4, 0) {}

std::string Memory::check(int64_t address) const {
    std::ostringstream os;
    if (address < 0 || address + 4 > static_cast<int64_t>(sizeBytes())) {
        os << "Memory address " << address << " is outside data memory [0, " << sizeBytes() - 4 << "]";
        return os.str();
    }
    if (address % 4 != 0) {
        os << "Unaligned word access at address " << address << " (lw/sw addresses must be multiples of 4)";
        return os.str();
    }
    return "";
}

}  // namespace mips
