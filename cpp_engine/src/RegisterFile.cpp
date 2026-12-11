#include "RegisterFile.h"

namespace mips {

bool RegisterFile::write(int r, int32_t value) {
    if (r <= 0 || r > 31) return false;  // $zero is never modified
    regs_[r] = value;
    return true;
}

}  // namespace mips
