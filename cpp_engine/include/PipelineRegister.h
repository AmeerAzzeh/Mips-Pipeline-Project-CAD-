// Pipeline registers (latches) between the five stages IF, RR, EX, MA, WR.
// Each latch carries the dynamic instance id (dyn) of the instruction it holds,
// or is a bubble / empty. Textbook names: IF/ID, ID/EX, EX/MEM, MEM/WB.
#pragma once
#include <cstdint>

namespace mips {

struct IF_RR {            // IF/RR  (textbook IF/ID)
    bool valid = false;
    int dyn = -1;         // dynamic instance id
    int idx = -1;         // static instruction index
    uint32_t pc = 0;
};

struct RR_EX {            // RR/EX  (textbook ID/EX)
    bool valid = false;
    bool bubble = false;  // a NOP inserted by a stall or flush
    int dyn = -1;
    int idx = -1;
    uint32_t pc = 0;
    int32_t rsVal = 0;    // values read from the register file in RR
    int32_t rtVal = 0;
};

struct EX_MA {            // EX/MA  (textbook EX/MEM)
    bool valid = false;
    bool bubble = false;
    int dyn = -1;
    int idx = -1;
    int32_t aluResult = 0;
    int32_t storeValue = 0;
    int dest = -1;
    bool isLoad = false;
    bool isStore = false;
};

struct MA_WR {            // MA/WR  (textbook MEM/WB)
    bool valid = false;
    bool bubble = false;
    int dyn = -1;
    int idx = -1;
    int32_t value = 0;    // ALU result or loaded word
    int dest = -1;
};

}  // namespace mips
