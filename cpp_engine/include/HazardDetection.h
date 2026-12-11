// Hazard detection unit (runtime stall decisions) and static dependency
// analysis (RAW / WAR / WAW classification for the Data Dependencies panel).
#pragma once
#include <string>
#include <vector>

#include "Instruction.h"
#include "Json.h"
#include "PipelineRegister.h"

namespace mips {

struct StallDecision {
    bool stall = false;
    bool loadUse = false;
    int reg = -1;
    int producerDyn = -1;
    int producerIdx = -1;
    std::string producerStage;  // stage the producer occupies this cycle (EX/MA/WR)
    std::string reason;
};

// Runs in the RR stage. Decides whether the instruction in RR may proceed.
//  * Without forwarding: the consumer may read a register in RR only after the
//    producer has finished WR (lecture model). With the optional split-cycle
//    register file (write first half, read second half) RR may coincide with WR.
//  * With forwarding: only the load-use case stalls (load in EX, user in RR).
class HazardDetectionUnit {
public:
    HazardDetectionUnit(bool forwarding, bool splitRegisterFile)
        : forwarding_(forwarding), split_(splitRegisterFile) {}
    StallDecision check(const Instruction& consumer, const Program& prog, const RR_EX& inEX,
                        const EX_MA& inMA, const MA_WR& inWR) const;

private:
    bool forwarding_;
    bool split_;
};

struct Dependency {
    std::string type;      // RAW, WAR, WAW
    int first = 0;         // earlier instruction (producer for RAW)
    int second = 0;        // later instruction (consumer for RAW)
    int reg = 0;
    int distance = 0;      // second - first
    bool pipelineHazard = false;
    bool forwardable = false;
    int stallsNoForwarding = 0;  // isolated estimate (only this pair in flight)
    int stallsForwarding = 0;
    std::string stagesNoForwarding;
    std::string stagesForwarding;
    std::string explanation;
};

// Static analysis in program order (straight-line view of the code).
std::vector<Dependency> analyzeDependencies(const Program& prog, bool splitRegisterFile);
Json dependenciesToJson(const std::vector<Dependency>& deps);

}  // namespace mips
