#include "Scheduler.h"

#include <algorithm>
#include <array>
#include <sstream>

namespace mips {

namespace {

std::string I(int k) { return "I" + std::to_string(k + 1); }

bool reads(const Instruction& in, int reg) {
    if (reg <= 0) return false;
    for (int r : in.srcRegs())
        if (r == reg) return true;
    return false;
}

// Incremental version of estimateTiming used by the list scheduler.
struct TimingState {
    bool fwd, split;
    std::vector<Instruction> seq;
    std::vector<int> rr;
    std::array<int, 32> lastWriter;
    int ifCycle = 1;
    TimingState(bool f, bool s) : fwd(f), split(s) { lastWriter.fill(-1); }

    int rrFor(const Instruction& in) const {
        int r = ifCycle + 1;
        for (int src : in.srcRegs()) {
            if (src == 0) continue;
            int p = lastWriter[src];
            if (p < 0) continue;
            int need;
            if (!fwd) need = split ? rr[p] + 3 : rr[p] + 4;   // after (or with) producer WR
            else need = seq[p].isLoad() ? rr[p] + 2 : rr[p] + 1;
            r = std::max(r, need);
        }
        return r;
    }
    int stallFor(const Instruction& in) const { return rrFor(in) - (ifCycle + 1); }
    void append(const Instruction& in) {
        int r = rrFor(in);
        seq.push_back(in);
        rr.push_back(r);
        ifCycle = r;  // the next instruction is fetched while this one is in RR
        int d = in.destReg();
        if (d > 0) lastWriter[d] = static_cast<int>(seq.size()) - 1;
    }
};

}  // namespace

TimingEstimate estimateTiming(const std::vector<Instruction>& seq, bool forwarding, bool split) {
    TimingEstimate e;
    TimingState st(forwarding, split);
    for (const auto& in : seq) {
        int s = st.stallFor(in);
        e.stall.push_back(s);
        e.stalls += s;
        st.append(in);
    }
    e.rr = st.rr;
    e.cycles = seq.empty() ? 0 : st.rr.back() + 3;
    return e;
}

bool Scheduler::mayAlias(const Program& prog, int i, int j) {
    const Instruction& a = prog.instrs[i];
    const Instruction& b = prog.instrs[j];
    if (a.rs != b.rs) return true;  // different base registers: cannot prove disjoint
    int lo = std::min(i, j), hi = std::max(i, j);
    // The base register must hold the same value for both accesses.
    for (int k = lo; k < hi; ++k)
        if (prog.instrs[k].destReg() == a.rs && a.rs != 0) return true;
    long long diff = static_cast<long long>(a.imm) - b.imm;
    return diff > -4 && diff < 4;  // word accesses overlap
}

std::string Scheduler::dependenceKind(const Program& prog, int i, int j) {
    const Instruction& a = prog.instrs[i];
    const Instruction& b = prog.instrs[j];
    std::string k;
    auto add = [&](const std::string& s) { k += (k.empty() ? "" : "+") + s; };
    int da = a.destReg(), db = b.destReg();
    if (da > 0 && reads(b, da)) add("RAW");
    if (db > 0 && reads(a, db)) add("WAR");
    if (da > 0 && da == db) add("WAW");
    if (a.isMemory() && b.isMemory() && !(a.isLoad() && b.isLoad()) && mayAlias(prog, i, j)) add("MEM");
    return k;
}

ScheduleResult Scheduler::schedule(const Program& prog, bool fwd, bool split) {
    ScheduleResult res;
    const int n = static_cast<int>(prog.size());
    res.program = prog;
    for (int k = 0; k < n; ++k) res.order.push_back(k);
    TimingEstimate orig = estimateTiming(prog.instrs, fwd, split);
    res.estimatedOriginalCycles = res.estimatedNewCycles = orig.cycles;
    if (n == 0) {
        res.notes.push_back("The program is empty.");
        return res;
    }

    // ---- 1. Basic blocks: a label starts a block, a branch/jump ends one.
    int start = 0;
    for (int k = 0; k < n; ++k) {
        if (k > start && !prog.instrs[k].labels.empty()) {
            res.blocks.push_back({start, k});
            start = k;
        }
        if (prog.instrs[k].isControl()) {
            res.blocks.push_back({start, k + 1});
            start = k + 1;
        }
    }
    if (start < n) res.blocks.push_back({start, n});

    // ---- 2. Dependency graph inside every block.
    std::vector<std::vector<int>> preds(n), succs(n);
    for (const auto& b : res.blocks)
        for (int j = b.first; j < b.second; ++j)
            for (int i = b.first; i < j; ++i) {
                std::string kind = dependenceKind(prog, i, j);
                bool control = prog.instrs[j].isControl() || prog.instrs[i].isControl();
                if (!kind.empty() || control) {
                    preds[j].push_back(i);
                    succs[i].push_back(j);
                    res.edges.push_back({i, j});
                    res.edgeKinds.push_back(kind.empty() ? "CTRL" : kind);
                }
            }
    std::vector<int> height(n, 0);
    for (int k = n - 1; k >= 0; --k)
        for (int s : succs[k]) height[k] = std::max(height[k], height[s] + 1 + (prog.instrs[k].isLoad() ? 1 : 0));

    // ---- 3. Greedy list scheduling: always pick a ready instruction that
    // causes the fewest stalls. Two tie-break policies are tried.
    auto run = [&](bool byHeight) {
        TimingState st(fwd, split);
        std::vector<int> order;
        for (const auto& b : res.blocks) {
            std::vector<int> remaining;
            int terminal = -1;
            for (int k = b.first; k < b.second; ++k) {
                if (prog.instrs[k].isControl() && k == b.second - 1) terminal = k;
                else remaining.push_back(k);
            }
            std::vector<bool> done(n, false);
            for (int k = 0; k < b.first; ++k) done[k] = true;
            while (!remaining.empty()) {
                int best = -1, bestStall = 1 << 30;
                for (int cand : remaining) {
                    bool ready = true;
                    for (int p : preds[cand])
                        if (!done[p]) { ready = false; break; }
                    if (!ready) continue;
                    int s = st.stallFor(prog.instrs[cand]);
                    bool better = s < bestStall;
                    if (!better && s == bestStall && byHeight)
                        better = height[cand] > height[best] || (height[cand] == height[best] && cand < best);
                    if (!better && s == bestStall && !byHeight) better = cand < best;
                    if (better) { best = cand; bestStall = s; }
                }
                done[best] = true;
                st.append(prog.instrs[best]);
                order.push_back(best);
                remaining.erase(std::find(remaining.begin(), remaining.end(), best));
            }
            if (terminal >= 0) {
                st.append(prog.instrs[terminal]);
                order.push_back(terminal);
            }
        }
        return order;
    };
    auto cost = [&](const std::vector<int>& order) {
        std::vector<Instruction> seq;
        for (int k : order) seq.push_back(prog.instrs[k]);
        return estimateTiming(seq, fwd, split);
    };

    std::vector<int> a = run(false), b = run(true);
    TimingEstimate ea = cost(a), eb = cost(b);
    std::vector<int> best = (eb.cycles < ea.cycles) ? b : a;
    TimingEstimate eBest = (eb.cycles < ea.cycles) ? eb : ea;

    if (eBest.cycles >= orig.cycles) {
        res.estimatedNewCycles = orig.cycles;
        if (orig.stalls == 0)
            res.notes.push_back("The original order already runs without data stalls in this mode, so no reordering is needed.");
        else
            res.notes.push_back("No safe reordering reduces the stalls: every instruction that could fill a stall slot depends "
                                "on the instruction it would have to pass (RAW/WAR/WAW), may alias in memory, or lies in "
                                "another basic block (labels and branches are scheduling barriers).");
        return res;
    }

    // ---- 4. Build the reordered program.
    res.changed = true;
    res.order = best;
    res.estimatedNewCycles = eBest.cycles;
    Program out = prog;
    out.instrs.clear();
    std::vector<int> newPos(n);
    for (int p = 0; p < n; ++p) newPos[best[p]] = p;
    for (const auto& blk : res.blocks) {
        for (int p = blk.first; p < blk.second; ++p) {
            Instruction in = prog.instrs[best[p]];
            in.labels = (p == blk.first) ? prog.instrs[blk.first].labels : std::vector<std::string>{};
            in.index = p;
            out.instrs.push_back(in);
        }
    }
    // Branch targets are block starts, whose positions are unchanged.
    res.program = out;

    // ---- 5. Explain every instruction that moved up.
    for (int p = 0; p < n; ++p) {
        int o = best[p];
        MoveInfo mv;
        mv.origIndex = o;
        mv.newIndex = p;
        mv.text = prog.instrs[o].toString();
        for (int q = p + 1; q < n; ++q)
            if (best[q] < o) mv.movedAbove.push_back(best[q]);
        if (mv.movedAbove.empty()) continue;
        std::sort(mv.movedAbove.begin(), mv.movedAbove.end());
        std::ostringstream os;
        os << I(o) << " '" << mv.text << "' moved up from position " << o + 1 << " to " << p + 1 << ", above ";
        for (size_t k = 0; k < mv.movedAbove.size(); ++k)
            os << (k ? ", " : "") << I(mv.movedAbove[k]);
        os << ". It is independent of them (no RAW, WAR or WAW on a shared register";
        if (prog.instrs[o].isMemory()) os << ", and its memory access cannot alias theirs";
        os << "), so moving it preserves the program's result. ";
        // Which consumers got their stall reduced?
        std::vector<std::string> helped;
        for (int origIdx = 0; origIdx < n; ++origIdx) {
            int before = orig.stall[origIdx];
            int after = eBest.stall[newPos[origIdx]];
            if (after < before)
                helped.push_back(I(origIdx) + " (" + std::to_string(before) + "→" + std::to_string(after) + " stalls)");
        }
        if (!helped.empty()) {
            os << "It now fills cycles that were stalls, separating dependent instructions: ";
            for (size_t k = 0; k < helped.size(); ++k) os << (k ? ", " : "") << helped[k];
            os << ".";
        }
        mv.reason = os.str();
        res.moves.push_back(mv);
    }
    res.notes.push_back("Greedy list scheduling inside each basic block: at every step the ready instruction that causes the "
                        "fewest stalls (given the current mode) is issued; ties keep the original order.");
    return res;
}

}  // namespace mips
