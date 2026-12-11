// Cycle-accurate five-stage pipelined MIPS CPU: IF, RR, EX, MA, WR.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ForwardingUnit.h"
#include "HazardDetection.h"
#include "Instruction.h"
#include "Json.h"
#include "Memory.h"
#include "PipelineRegister.h"
#include "RegisterFile.h"

namespace mips {

struct SimConfig {
    bool forwarding = false;
    bool reorder = false;
    bool splitRegisterFile = false;  // write in first half, read in second half of a cycle
    uint32_t memBytes = 1024;
    int maxCycles = 2000;
};

struct InitialState {
    std::vector<std::pair<int, int32_t>> regs;
    std::vector<std::pair<uint32_t, int32_t>> mem;  // byte address (word aligned) -> value
};

struct DynRow {                    // one dynamic instance of a static instruction
    int id = 0;
    int idx = 0;
    uint32_t pc = 0;
    std::map<int, std::string> cells;  // cycle -> IF/RR/EX/MA/WR/STALL/FLUSH
    bool flushed = false;
    bool committed = false;
};

struct StallRecord {
    int cycle, consumerDyn, consumerIdx, producerDyn, producerIdx, reg;
    std::string producerStage;
    bool loadUse;
};

struct ForwardRecord {
    int cycle, producerDyn, producerIdx, consumerDyn, consumerIdx, reg;
    int32_t value;
    std::string path, operand, signal;
};

class PipelineCPU {
public:
    PipelineCPU(const Program& prog, const SimConfig& cfg, const InitialState& init);
    void run();
    Json toJson() const;

    // Accessors (used by tests and the engine)
    const RegisterFile& registers() const { return regs_; }
    const Memory& memory() const { return mem_; }
    int cycles() const { return cycles_; }
    int stalls() const { return static_cast<int>(stallRecords_.size()); }
    int forwards() const { return static_cast<int>(forwardRecords_.size()); }
    int flushes() const { return flushes_; }
    int committed() const { return committed_; }
    int branchesTaken() const { return branchesTaken_; }
    const std::string& error() const { return error_; }
    const std::string& internalError() const { return internalError_; }
    const std::vector<DynRow>& rows() const { return rows_; }
    const std::vector<StallRecord>& stallRecords() const { return stallRecords_; }
    const std::vector<ForwardRecord>& forwardRecords() const { return forwardRecords_; }
    // Timeline row as a compact string, e.g. "IF RR EX MA WR" (cycles 1..N).
    std::string rowString(int dyn) const;

private:
    const Program& prog_;
    SimConfig cfg_;
    RegisterFile regs_;
    Memory mem_;
    InitialState init_;
    std::vector<DynRow> rows_;
    std::vector<Json> cycleRecords_;
    std::vector<StallRecord> stallRecords_;
    std::vector<ForwardRecord> forwardRecords_;
    Json memWrites_ = Json::array();
    Json flushEvents_ = Json::array();
    int cycles_ = 0;
    int flushes_ = 0;
    int committed_ = 0;
    int branchesTaken_ = 0;
    int jumps_ = 0;
    int loadUseStalls_ = 0;
    std::string error_;
    std::string internalError_;
    bool truncated_ = false;

    int newRow(int idx, uint32_t pc);
    void setCell(int dyn, int cycle, const std::string& s) { rows_[dyn].cells[cycle] = s; }
    std::string text(int idx) const { return prog_.instrs[idx].toString(); }
    Json stageView(int dyn, const std::string& state, const std::string& desc) const;
};

// Parse, optionally reorder, simulate and serialise one execution mode.
Json runEngine(const std::string& source, const SimConfig& cfg, const InitialState& init);
Json validateSource(const std::string& source, bool split);

}  // namespace mips
