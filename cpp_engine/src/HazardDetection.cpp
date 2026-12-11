#include "HazardDetection.h"

#include <algorithm>

namespace mips {

namespace {
std::string I(int k) { return "I" + std::to_string(k + 1); }
}

StallDecision HazardDetectionUnit::check(const Instruction& c, const Program& prog, const RR_EX& inEX,
                                         const EX_MA& inMA, const MA_WR& inWR) const {
    StallDecision d;
    for (int reg : c.srcRegs()) {
        if (reg == 0) continue;
        if (forwarding_) {
            // Load-use: the loaded word only exists at the end of MA, too late
            // for the EX stage of the very next instruction.
            if (inEX.valid && prog.instrs[inEX.idx].isLoad() && prog.instrs[inEX.idx].destReg() == reg) {
                d.stall = true;
                d.loadUse = true;
                d.reg = reg;
                d.producerDyn = inEX.dyn;
                d.producerIdx = inEX.idx;
                d.producerStage = "EX";
                d.reason = "Load-use hazard: " + I(inEX.idx) + " (lw) is in EX and its data for " + regName(reg) +
                           " is only available after MA. One bubble is inserted, then MA/WR → EX forwarding supplies it.";
                return d;
            }
            continue;
        }
        // No forwarding: the newest in-flight producer decides.
        struct Slot { bool valid; int dyn; int idx; const char* stage; };
        Slot slots[3] = {{inEX.valid, inEX.dyn, inEX.idx, "EX"},
                         {inMA.valid, inMA.dyn, inMA.idx, "MA"},
                         {inWR.valid && !split_, inWR.dyn, inWR.idx, "WR"}};
        for (const auto& s : slots) {
            if (!s.valid) continue;
            if (prog.instrs[s.idx].destReg() == reg) {
                d.stall = true;
                d.reg = reg;
                d.producerDyn = s.dyn;
                d.producerIdx = s.idx;
                d.producerStage = s.stage;
                d.loadUse = prog.instrs[s.idx].isLoad();
                d.reason = "RAW hazard on " + regName(reg) + ": producer " + I(s.idx) + " is in " + s.stage +
                           " and has not written the register file yet. RR must wait until after its WR (no forwarding).";
                return d;
            }
        }
    }
    return d;
}

std::vector<Dependency> analyzeDependencies(const Program& prog, bool split) {
    std::vector<Dependency> out;
    const int n = static_cast<int>(prog.size());
    const int window = split ? 2 : 3;  // largest distance that still stalls without forwarding
    for (int j = 0; j < n; ++j) {
        const Instruction& cj = prog.instrs[j];
        // RAW: nearest earlier writer of each source register.
        std::vector<int> seen;
        for (int reg : cj.srcRegs()) {
            if (reg == 0 || std::find(seen.begin(), seen.end(), reg) != seen.end()) continue;
            seen.push_back(reg);
            for (int i = j - 1; i >= 0; --i) {
                if (prog.instrs[i].destReg() != reg) continue;
                Dependency d;
                d.type = "RAW";
                d.first = i;
                d.second = j;
                d.reg = reg;
                d.distance = j - i;
                bool load = prog.instrs[i].isLoad();
                d.stallsNoForwarding = std::max(0, window + 1 - d.distance);
                d.stallsForwarding = (load && d.distance == 1) ? 1 : 0;
                d.pipelineHazard = d.stallsNoForwarding > 0;
                d.forwardable = true;
                d.stagesNoForwarding = d.pipelineHazard
                    ? I(i) + " WR → " + I(j) + " RR (RR waits until after WR)"
                    : "Register file (" + I(i) + " has already written " + regName(reg) + ")";
                if (!d.pipelineHazard) {
                    d.stagesForwarding = "Register file (no forwarding needed)";
                } else if (d.distance == 1) {
                    d.stagesForwarding = load ? "MA/WR → EX after 1 stall (load-use)" : "EX/MA → EX";
                } else if (d.distance == 2) {
                    d.stagesForwarding = "MA/WR → EX";
                } else {
                    d.stagesForwarding = "WR → RR (register-file bypass)";
                }
                if (!d.pipelineHazard)
                    d.explanation = "True dependency, but " + I(i) + " has completed WR before " + I(j) +
                                    " reaches RR, so it is not a pipeline hazard.";
                else if (load && d.distance == 1)
                    d.explanation = "Load-use hazard: the loaded value appears at the end of MA, one cycle too late for EX. "
                                    "Forwarding reduces " + std::to_string(d.stallsNoForwarding) + " stalls to 1.";
                else
                    d.explanation = "RAW data hazard: " + I(j) + " needs " + regName(reg) + " before " + I(i) +
                                    " writes it. Forwarding removes all " + std::to_string(d.stallsNoForwarding) + " stall(s).";
                out.push_back(d);
                break;
            }
        }
        // WAR / WAW against earlier instructions since the previous writer.
        int dest = cj.destReg();
        if (dest > 0) {
            for (int i = j - 1; i >= 0; --i) {
                const Instruction& ci = prog.instrs[i];
                auto srcs = ci.srcRegs();
                if (std::find(srcs.begin(), srcs.end(), dest) != srcs.end()) {
                    Dependency d;
                    d.type = "WAR";
                    d.first = i;
                    d.second = j;
                    d.reg = dest;
                    d.distance = j - i;
                    d.stagesNoForwarding = I(i) + " reads in RR (stage 2) long before " + I(j) + " writes in WR (stage 5)";
                    d.stagesForwarding = d.stagesNoForwarding;
                    d.explanation = "Anti-dependency (name dependency). Not a hazard in this in-order 5-stage pipeline: "
                                    "reads always happen before later writes. It does constrain instruction reordering.";
                    out.push_back(d);
                }
                if (ci.destReg() == dest) {
                    Dependency d;
                    d.type = "WAW";
                    d.first = i;
                    d.second = j;
                    d.reg = dest;
                    d.distance = j - i;
                    d.stagesNoForwarding = "Both write in WR, in program order";
                    d.stagesForwarding = d.stagesNoForwarding;
                    d.explanation = "Output dependency. Not a hazard here: all writes happen in WR in program order. "
                                    "The scheduler must keep the two writes in this order.";
                    out.push_back(d);
                    break;  // earlier pairs are covered by the previous writer
                }
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Dependency& a, const Dependency& b) {
        return a.second != b.second ? a.second < b.second : a.first < b.first;
    });
    return out;
}

Json dependenciesToJson(const std::vector<Dependency>& deps) {
    Json arr = Json::array();
    for (const auto& d : deps) {
        Json o = Json::object();
        o.set("type", d.type)
         .set("first", d.first)
         .set("second", d.second)
         .set("reg", d.reg)
         .set("regName", regName(d.reg))
         .set("distance", d.distance)
         .set("pipelineHazard", d.pipelineHazard)
         .set("forwardable", d.forwardable)
         .set("stallsNoForwarding", d.stallsNoForwarding)
         .set("stallsForwarding", d.stallsForwarding)
         .set("stagesNoForwarding", d.stagesNoForwarding)
         .set("stagesForwarding", d.stagesForwarding)
         .set("explanation", d.explanation);
        arr.push(std::move(o));
    }
    return arr;
}

}  // namespace mips
