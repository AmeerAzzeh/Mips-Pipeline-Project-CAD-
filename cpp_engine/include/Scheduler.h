// Static instruction scheduler (compile-time reordering) that removes
// pipeline stalls while preserving program semantics.
#pragma once
#include <string>
#include <vector>

#include "Instruction.h"
#include "Json.h"

namespace mips {

// Analytic timing model of straight-line code (no branches taken).
// Mirrors the cycle-accurate simulator: IF(k+1) happens in RR(k)'s cycle.
struct TimingEstimate {
    int cycles = 0;
    int stalls = 0;
    std::vector<int> rr;     // RR cycle per instruction
    std::vector<int> stall;  // stall cycles per instruction
};
TimingEstimate estimateTiming(const std::vector<Instruction>& seq, bool forwarding, bool split);

struct MoveInfo {
    int origIndex = 0;
    int newIndex = 0;
    std::string text;
    std::vector<int> movedAbove;  // original indices it now precedes
    std::string reason;
};

struct ScheduleResult {
    Program program;               // reordered program
    std::vector<int> order;        // order[newPos] = original index
    bool changed = false;
    std::vector<MoveInfo> moves;
    int estimatedOriginalCycles = 0;
    int estimatedNewCycles = 0;
    std::vector<std::string> notes;
    std::vector<std::pair<int, int>> blocks;  // basic blocks [start, end)
    std::vector<std::pair<int, int>> edges;   // dependency graph (orig i -> orig j)
    std::vector<std::string> edgeKinds;
};

class Scheduler {
public:
    static ScheduleResult schedule(const Program& prog, bool forwarding, bool split);
    // True when the two memory operations may touch the same word.
    static bool mayAlias(const Program& prog, int i, int j);
    static std::string dependenceKind(const Program& prog, int i, int j);  // "" when independent
};

}  // namespace mips
