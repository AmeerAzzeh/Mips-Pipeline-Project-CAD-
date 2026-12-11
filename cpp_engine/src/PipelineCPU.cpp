#include "PipelineCPU.h"

#include <cstdio>
#include <sstream>

namespace mips {

namespace {

std::string I(int k) { return "I" + std::to_string(k + 1); }
std::string hex(uint32_t v, int digits = 4) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%0*X", digits, v);
    return buf;
}
std::string num(int32_t v) { return std::to_string(v); }

struct AluOut {
    int32_t result = 0;
    bool taken = false;
    std::string desc;
};

// The ALU. Arithmetic wraps modulo 2^32 (no overflow exceptions).
AluOut alu(const Instruction& in, int32_t a, int32_t b) {
    AluOut o;
    const uint32_t ua = static_cast<uint32_t>(a), ub = static_cast<uint32_t>(b);
    const uint32_t uimm = static_cast<uint32_t>(in.imm);
    auto bin = [&](const char* sym, int32_t x, int32_t y, int32_t r) {
        return std::string("ALU: ") + num(x) + " " + sym + " " + num(y) + " = " + num(r);
    };
    switch (in.op) {
        case Op::ADD: o.result = static_cast<int32_t>(ua + ub); o.desc = bin("+", a, b, o.result); break;
        case Op::ADDI: o.result = static_cast<int32_t>(ua + uimm); o.desc = bin("+", a, in.imm, o.result); break;
        case Op::SUB: o.result = static_cast<int32_t>(ua - ub); o.desc = bin("-", a, b, o.result); break;
        case Op::MUL:
            o.result = static_cast<int32_t>(static_cast<uint32_t>(static_cast<int64_t>(a) * static_cast<int64_t>(b)));
            o.desc = bin("×", a, b, o.result) + " (low 32 bits)";
            break;
        case Op::AND: o.result = a & b; o.desc = bin("AND", a, b, o.result); break;
        case Op::ANDI: o.result = static_cast<int32_t>(ua & (uimm & 0xFFFFu)); o.desc = bin("AND", a, in.imm, o.result); break;
        case Op::OR: o.result = a | b; o.desc = bin("OR", a, b, o.result); break;
        case Op::ORI: o.result = static_cast<int32_t>(ua | (uimm & 0xFFFFu)); o.desc = bin("OR", a, in.imm, o.result); break;
        case Op::XOR: o.result = a ^ b; o.desc = bin("XOR", a, b, o.result); break;
        case Op::XORI: o.result = static_cast<int32_t>(ua ^ (uimm & 0xFFFFu)); o.desc = bin("XOR", a, in.imm, o.result); break;
        case Op::NOR: o.result = ~(a | b); o.desc = bin("NOR", a, b, o.result); break;
        case Op::SLL: o.result = static_cast<int32_t>(ub << in.shamt); o.desc = bin("<<", b, in.shamt, o.result); break;
        case Op::SRL: o.result = static_cast<int32_t>(ub >> in.shamt); o.desc = bin(">>>", b, in.shamt, o.result) + " (logical)"; break;
        case Op::SRA: {
            // Arithmetic shift written portably (sign-fill).
            uint32_t r = ub >> in.shamt;
            if (b < 0 && in.shamt > 0) r |= ~(0xFFFFFFFFu >> in.shamt);
            o.result = static_cast<int32_t>(r);
            o.desc = bin(">>", b, in.shamt, o.result) + " (arithmetic)";
            break;
        }
        case Op::SLT: o.result = a < b ? 1 : 0; o.desc = "ALU: " + num(a) + " < " + num(b) + " ? → " + num(o.result); break;
        case Op::SLTI: o.result = a < in.imm ? 1 : 0; o.desc = "ALU: " + num(a) + " < " + num(in.imm) + " ? → " + num(o.result); break;
        case Op::LW:
        case Op::SW:
            o.result = static_cast<int32_t>(ua + uimm);
            o.desc = "Address = base " + num(a) + " + offset " + num(in.imm) + " = " + num(o.result);
            break;
        case Op::BEQ:
            o.taken = a == b;
            o.desc = "Compare " + num(a) + " == " + num(b) + " → " + (o.taken ? "TAKEN" : "not taken");
            break;
        case Op::BNE:
            o.taken = a != b;
            o.desc = "Compare " + num(a) + " != " + num(b) + " → " + (o.taken ? "TAKEN" : "not taken");
            break;
        case Op::J: o.desc = "Jump (target already resolved in RR)"; break;
        case Op::NOP: o.desc = "NOP: ALU idle"; break;
    }
    return o;
}

}  // namespace

PipelineCPU::PipelineCPU(const Program& prog, const SimConfig& cfg, const InitialState& init)
    : prog_(prog), cfg_(cfg), mem_(cfg.memBytes), init_(init) {
    for (auto& r : init.regs) regs_.write(r.first, r.second);
    for (auto& m : init.mem)
        if (mem_.check(m.first).empty()) mem_.store(m.first, m.second);
}

int PipelineCPU::newRow(int idx, uint32_t pc) {
    DynRow r;
    r.id = static_cast<int>(rows_.size());
    r.idx = idx;
    r.pc = pc;
    rows_.push_back(r);
    return r.id;
}

Json PipelineCPU::stageView(int dyn, const std::string& state, const std::string& desc) const {
    Json v = Json::object();
    v.set("state", state);
    if (dyn >= 0) {
        v.set("dyn", dyn).set("idx", rows_[dyn].idx).set("text", text(rows_[dyn].idx));
    } else {
        v.set("dyn", Json()).set("idx", Json()).set("text", state == "bubble" ? "bubble (nop)" : "");
    }
    v.set("desc", desc);
    return v;
}

std::string PipelineCPU::rowString(int dyn) const {
    std::string s;
    const auto& r = rows_[dyn];
    int last = r.cells.empty() ? 0 : r.cells.rbegin()->first;
    for (int c = 1; c <= last; ++c) {
        auto it = r.cells.find(c);
        if (!s.empty()) s += ' ';
        s += it == r.cells.end() ? "." : it->second;
    }
    return s;
}

void PipelineCPU::run() {
    const uint32_t n = static_cast<uint32_t>(prog_.size());
    HazardDetectionUnit hdu(cfg_.forwarding, cfg_.splitRegisterFile);
    ForwardingUnit fu;
    IF_RR ifrr;
    RR_EX rrex;
    EX_MA exma;
    MA_WR mawr;
    uint32_t pc = 0;
    int cycle = 0;
    bool abort = false;

    while (!abort) {
        bool empty = !ifrr.valid && !rrex.valid && !exma.valid && !mawr.valid;
        if (empty && pc / 4 >= n) break;
        if (cycle >= cfg_.maxCycles) {
            truncated_ = true;
            error_ = "Simulation stopped after " + std::to_string(cfg_.maxCycles) +
                     " cycles (cycle limit). The program may contain an infinite loop.";
            break;
        }
        ++cycle;
        Json events = Json::array();
        Json stages = Json::object();
        Json regReads = Json::array();
        Json aluJson;
        Json memJson;
        IF_RR nIfrr;
        RR_EX nRrex;
        EX_MA nExma;
        MA_WR nMawr;
        const uint32_t pcAtStart = pc;

        // ------------------------------------------------------------ WR
        Json wrView;
        if (mawr.valid) {
            const Instruction& in = prog_.instrs[mawr.idx];
            setCell(mawr.dyn, cycle, "WR");
            std::string desc;
            if (mawr.dest > 0) {
                regs_.write(mawr.dest, mawr.value);
                desc = "Write result: " + regName(mawr.dest) + " ← " + num(mawr.value) + ". " + I(mawr.idx) + " completes.";
                events.push(Json::object().set("type", "regwrite").set("dyn", mawr.dyn).set("idx", mawr.idx)
                                .set("reg", mawr.dest).set("value", mawr.value)
                                .set("msg", I(mawr.idx) + " writes " + regName(mawr.dest) + " = " + num(mawr.value)));
            } else if (in.destReg() == 0) {
                desc = "Destination is $zero: the write is discarded. " + I(mawr.idx) + " completes.";
            } else {
                desc = "No register result (" + in.mnemonic() + "). " + I(mawr.idx) + " completes.";
            }
            rows_[mawr.dyn].committed = true;
            ++committed_;
            wrView = stageView(mawr.dyn, "active", desc);
        } else {
            wrView = mawr.bubble ? stageView(-1, "bubble", "Bubble: nothing to write") : stageView(-1, "empty", "Idle");
        }

        // ------------------------------------------------------------ MA
        Json maView;
        if (exma.valid) {
            const Instruction& in = prog_.instrs[exma.idx];
            setCell(exma.dyn, cycle, "MA");
            nMawr.valid = true;
            nMawr.dyn = exma.dyn;
            nMawr.idx = exma.idx;
            nMawr.dest = exma.dest;
            nMawr.value = exma.aluResult;
            std::string desc;
            if (exma.isLoad || exma.isStore) {
                std::string err = mem_.check(exma.aluResult);
                if (!err.empty()) {
                    error_ = "Cycle " + std::to_string(cycle) + ", " + I(exma.idx) + " '" + in.toString() + "': " + err + ".";
                    abort = true;
                    desc = "Memory fault: " + err;
                } else if (exma.isLoad) {
                    uint32_t addr = static_cast<uint32_t>(exma.aluResult);
                    nMawr.value = mem_.load(addr);
                    desc = "Load: read Mem[" + num(exma.aluResult) + "] = " + num(nMawr.value);
                    memJson = Json::object().set("type", "load").set("addr", addr).set("value", nMawr.value).set("dyn", exma.dyn);
                    events.push(Json::object().set("type", "memread").set("dyn", exma.dyn).set("idx", exma.idx)
                                    .set("addr", addr).set("value", nMawr.value)
                                    .set("msg", I(exma.idx) + " loads Mem[" + num(exma.aluResult) + "] = " + num(nMawr.value)));
                } else {
                    uint32_t addr = static_cast<uint32_t>(exma.aluResult);
                    int32_t old = mem_.load(addr);
                    mem_.store(addr, exma.storeValue);
                    desc = "Store: Mem[" + num(exma.aluResult) + "] ← " + num(exma.storeValue) + " (was " + num(old) + ")";
                    memJson = Json::object().set("type", "store").set("addr", addr).set("value", exma.storeValue)
                                  .set("old", old).set("dyn", exma.dyn);
                    memWrites_.push(Json::object().set("cycle", cycle).set("addr", addr).set("old", old)
                                        .set("value", exma.storeValue).set("dyn", exma.dyn).set("idx", exma.idx));
                    events.push(Json::object().set("type", "memwrite").set("dyn", exma.dyn).set("idx", exma.idx)
                                    .set("addr", addr).set("value", exma.storeValue)
                                    .set("msg", I(exma.idx) + " stores " + num(exma.storeValue) + " to Mem[" + num(exma.aluResult) + "]"));
                }
            } else if (exma.dest > 0) {
                desc = "No memory access: ALU result " + num(exma.aluResult) + " passes to MA/WR";
            } else {
                desc = "No memory access";
            }
            maView = stageView(exma.dyn, "active", desc);
        } else {
            if (exma.bubble) nMawr.bubble = true;
            maView = exma.bubble ? stageView(-1, "bubble", "Bubble passes through MA") : stageView(-1, "empty", "Idle");
        }

        // ------------------------------------------------------------ EX
        bool flush = false;
        int flushTarget = -1;
        int flushCause = -1;
        Json exView;
        std::string fwdA = "00", fwdB = "00";
        if (rrex.valid) {
            const Instruction& in = prog_.instrs[rrex.idx];
            setCell(rrex.dyn, cycle, "EX");
            int32_t a = rrex.rsVal, b = rrex.rtVal;
            std::string fwdNote;
            if (cfg_.forwarding) {
                for (auto& src : in.namedSources()) {
                    if (src.second == 0) continue;
                    if (exma.valid && exma.isLoad && exma.dest == src.second)
                        internalError_ = "Load-use violation at cycle " + std::to_string(cycle);
                    ForwardDecision fd = fu.resolve(src.second, exma, mawr);
                    if (fd.source == ForwardSource::None) continue;
                    if (src.first == "rs") { a = fd.value; fwdA = fd.signal(); }
                    else { b = fd.value; fwdB = fd.signal(); }
                    ForwardRecord fr{cycle, fd.producerDyn, fd.producerIdx, rrex.dyn, rrex.idx, src.second, fd.value,
                                     fd.path(), src.first, fd.signal()};
                    forwardRecords_.push_back(fr);
                    const std::string what = prog_.instrs[fd.producerIdx].isLoad() ? "loaded data" : "ALU result";
                    fwdNote += " " + regName(src.second) + "=" + num(fd.value) + " (" + what + " of " + I(fd.producerIdx) + ") forwarded via " + fd.path() + ".";
                    events.push(Json::object().set("type", "forward").set("path", fd.path()).set("from", fd.source == ForwardSource::EX_MA ? "EX/MA" : "MA/WR")
                                    .set("to", "EX").set("reg", src.second).set("value", fd.value).set("operand", src.first)
                                    .set("signal", fd.signal()).set("producerDyn", fd.producerDyn).set("producerIdx", fd.producerIdx)
                                    .set("consumerDyn", rrex.dyn).set("consumerIdx", rrex.idx)
                                    .set("msg", "Forward " + regName(src.second) + " = " + num(fd.value) + " (" + what + " of " + I(fd.producerIdx) + ") via " + fd.path() + " → " + I(rrex.idx)));
                }
            }
            AluOut out = alu(in, a, b);
            nExma.valid = true;
            nExma.dyn = rrex.dyn;
            nExma.idx = rrex.idx;
            nExma.aluResult = out.result;
            nExma.storeValue = b;
            nExma.dest = in.destReg();
            nExma.isLoad = in.isLoad();
            nExma.isStore = in.isStore();
            aluJson = Json::object().set("dyn", rrex.dyn).set("idx", rrex.idx).set("op", in.mnemonic())
                          .set("a", a).set("b", in.format() == Format::I || in.isMemory() ? in.imm : (in.format() == Format::Shift ? in.shamt : b))
                          .set("result", out.result).set("forwardA", fwdA).set("forwardB", fwdB).set("desc", out.desc);
            std::string desc = out.desc + "." + fwdNote;
            if (in.isBranch()) {
                aluJson.set("taken", out.taken);
                if (out.taken) {
                    flush = true;
                    flushTarget = in.target;
                    flushCause = rrex.dyn;
                    ++branchesTaken_;
                    desc += " Branch resolved in EX: PC ← " + hex(static_cast<uint32_t>(in.target) * 4) + " (" + in.targetLabel +
                            "); the 2 younger instructions in RR and IF are flushed.";
                    events.push(Json::object().set("type", "branch").set("dyn", rrex.dyn).set("idx", rrex.idx).set("taken", true)
                                    .set("msg", I(rrex.idx) + " branch TAKEN to " + in.targetLabel + " — flush RR and IF"));
                } else {
                    desc += " Not taken: predict-not-taken was correct, no penalty.";
                    events.push(Json::object().set("type", "branch").set("dyn", rrex.dyn).set("idx", rrex.idx).set("taken", false)
                                    .set("msg", I(rrex.idx) + " branch not taken (no penalty)"));
                }
            }
            exView = stageView(rrex.dyn, "active", desc);
        } else {
            if (rrex.bubble) nExma.bubble = true;
            exView = rrex.bubble ? stageView(-1, "bubble", "Bubble (nop) in EX: inserted by a stall or flush") : stageView(-1, "empty", "Idle");
        }

        // ------------------------------------------------------------ RR
        bool stall = false;
        bool jumpTaken = false;
        int jumpTarget = -1;
        Json rrView;
        Json stallJson;
        if (ifrr.valid) {
            const Instruction& in = prog_.instrs[ifrr.idx];
            if (flush) {
                setCell(ifrr.dyn, cycle, "RR");
                rows_[ifrr.dyn].flushed = true;
                setCell(ifrr.dyn, cycle + 1, "FLUSH");
                ++flushes_;
                nRrex.bubble = true;
                flushEvents_.push(Json::object().set("cycle", cycle).set("dyn", ifrr.dyn).set("idx", ifrr.idx).set("stage", "RR").set("causeDyn", flushCause));
                events.push(Json::object().set("type", "flush").set("dyn", ifrr.dyn).set("idx", ifrr.idx)
                                .set("msg", I(ifrr.idx) + " (wrong path) flushed from RR"));
                rrView = stageView(ifrr.dyn, "flushed", "Wrong-path instruction: flushed by the taken branch, becomes a bubble.");
            } else {
                StallDecision sd = hdu.check(in, prog_, rrex, exma, mawr);
                if (sd.stall) {
                    stall = true;
                    setCell(ifrr.dyn, cycle, "STALL");
                    nIfrr = ifrr;
                    nRrex.bubble = true;
                    if (sd.loadUse) ++loadUseStalls_;
                    stallRecords_.push_back({cycle, ifrr.dyn, ifrr.idx, sd.producerDyn, sd.producerIdx, sd.reg, sd.producerStage, sd.loadUse});
                    stallJson = Json::object().set("reg", sd.reg).set("producerDyn", sd.producerDyn).set("producerIdx", sd.producerIdx)
                                    .set("consumerDyn", ifrr.dyn).set("consumerIdx", ifrr.idx).set("producerStage", sd.producerStage)
                                    .set("loadUse", sd.loadUse).set("reason", sd.reason);
                    events.push(Json::object().set("type", "stall").set("dyn", ifrr.dyn).set("idx", ifrr.idx).set("reg", sd.reg)
                                    .set("producerIdx", sd.producerIdx).set("loadUse", sd.loadUse)
                                    .set("msg", "STALL " + I(ifrr.idx) + ": waits for " + regName(sd.reg) + " from " + I(sd.producerIdx) +
                                                    " (in " + sd.producerStage + "). Bubble inserted into EX, PC and IF/RR held."));
                    rrView = stageView(ifrr.dyn, "stall", sd.reason);
                } else {
                    setCell(ifrr.dyn, cycle, "RR");
                    nRrex.valid = true;
                    nRrex.dyn = ifrr.dyn;
                    nRrex.idx = ifrr.idx;
                    nRrex.pc = ifrr.pc;
                    nRrex.rsVal = regs_.read(in.rs);
                    nRrex.rtVal = regs_.read(in.rt);
                    std::string desc = "Decode '" + in.mnemonic() + "' (" + in.category() + ")";
                    auto srcs = in.namedSources();
                    if (!srcs.empty()) desc += "; read";
                    bool firstRead = true;
                    for (auto& s : srcs) {
                        int32_t v = regs_.read(s.second);
                        regReads.push(Json::object().set("reg", s.second).set("value", v).set("operand", s.first).set("dyn", ifrr.dyn));
                        desc += std::string(firstRead ? " " : ", ") + regName(s.second) + " = " + num(v);
                        firstRead = false;
                        // Value written by WR in this same cycle?
                        bool newer = (rrex.valid && prog_.instrs[rrex.idx].destReg() == s.second) ||
                                     (exma.valid && exma.dest == s.second);
                        if (s.second != 0 && mawr.valid && mawr.dest == s.second && !newer) {
                            if (cfg_.splitRegisterFile) {
                                desc += " (written by " + I(mawr.idx) + " in the first half of this cycle)";
                            } else if (cfg_.forwarding) {
                                ForwardRecord fr{cycle, mawr.dyn, mawr.idx, ifrr.dyn, ifrr.idx, s.second, mawr.value,
                                                 "WR → RR", s.first, "bypass"};
                                forwardRecords_.push_back(fr);
                                desc += " (bypassed from WR of " + I(mawr.idx) + ")";
                                events.push(Json::object().set("type", "forward").set("path", "WR → RR").set("from", "WR").set("to", "RR")
                                                .set("reg", s.second).set("value", mawr.value).set("operand", s.first).set("signal", "bypass")
                                                .set("producerDyn", mawr.dyn).set("producerIdx", mawr.idx)
                                                .set("consumerDyn", ifrr.dyn).set("consumerIdx", ifrr.idx)
                                                .set("msg", "Register-file bypass " + regName(s.second) + " = " + num(mawr.value) + " (" + std::string(prog_.instrs[mawr.idx].isLoad() ? "loaded data" : "ALU result") + " of " +
                                                                I(mawr.idx) + ") WR → " + I(ifrr.idx) + " RR"));
                            }
                        }
                    }
                    if (in.isJump()) {
                        jumpTaken = true;
                        jumpTarget = in.target;
                        ++jumps_;
                        desc += ". Jump resolved in RR: PC ← " + hex(static_cast<uint32_t>(in.target) * 4) + " (" + in.targetLabel +
                                "); the instruction fetched this cycle is flushed.";
                        events.push(Json::object().set("type", "jump").set("dyn", ifrr.dyn).set("idx", ifrr.idx)
                                        .set("msg", I(ifrr.idx) + " jump to " + in.targetLabel + " — flush IF"));
                    }
                    rrView = stageView(ifrr.dyn, "active", desc);
                }
            }
        } else {
            rrView = stageView(-1, "empty", "Idle");
        }

        // ------------------------------------------------------------ IF
        Json ifView;
        if (!stall) {
            if (pc / 4 < n) {
                int idx = static_cast<int>(pc / 4);
                int dyn = newRow(idx, pc);
                setCell(dyn, cycle, "IF");
                if (flush || jumpTaken) {
                    rows_[dyn].flushed = true;
                    setCell(dyn, cycle + 1, "FLUSH");
                    ++flushes_;
                    flushEvents_.push(Json::object().set("cycle", cycle).set("dyn", dyn).set("idx", idx).set("stage", "IF")
                                          .set("causeDyn", flush ? flushCause : ifrr.dyn));
                    events.push(Json::object().set("type", "flush").set("dyn", dyn).set("idx", idx)
                                    .set("msg", I(idx) + " (wrong path) flushed from IF"));
                    ifView = stageView(dyn, "flushed", "Fetched from PC " + hex(pc) + " on the wrong path; flushed (never commits).");
                } else {
                    nIfrr.valid = true;
                    nIfrr.dyn = dyn;
                    nIfrr.idx = idx;
                    nIfrr.pc = pc;
                    ifView = stageView(dyn, "active", "Fetch from instruction memory at PC " + hex(pc) + "; PC ← " + hex(pc + 4));
                }
                pc += 4;
            } else {
                ifView = stageView(-1, "empty", "PC " + hex(pc) + " is past the end of the program: nothing to fetch");
            }
        } else {
            ifView = stageView(-1, "held", "Fetch delayed: PC held at " + hex(pc) + " because RR is stalled");
        }
        if (flush) pc = static_cast<uint32_t>(flushTarget) * 4;
        else if (jumpTaken) pc = static_cast<uint32_t>(jumpTarget) * 4;

        stages.set("IF", ifView).set("RR", rrView).set("EX", exView).set("MA", maView).set("WR", wrView);
        Json regsArr = Json::array();
        for (int r = 0; r < 32; ++r) regsArr.push(regs_.read(r));
        Json rec = Json::object();
        rec.set("cycle", cycle)
           .set("pc", pcAtStart)
           .set("nextPc", pc)
           .set("stages", stages)
           .set("stall", stall)
           .set("stallInfo", stallJson)
           .set("flush", flush || jumpTaken)
           .set("forwardA", fwdA)
           .set("forwardB", fwdB)
           .set("regReads", regReads)
           .set("alu", aluJson)
           .set("mem", memJson)
           .set("events", events)
           .set("regs", regsArr);
        cycleRecords_.push_back(std::move(rec));

        ifrr = nIfrr;
        rrex = nRrex;
        exma = nExma;
        mawr = nMawr;
        cycles_ = cycle;
    }
}

Json PipelineCPU::toJson() const {
    Json o = Json::object();
    // Timeline
    Json rows = Json::array();
    for (const auto& r : rows_) {
        Json cells = Json::object();
        for (auto& kv : r.cells) cells.set(std::to_string(kv.first), kv.second);
        rows.push(Json::object().set("id", r.id).set("idx", r.idx).set("pc", r.pc).set("text", text(r.idx))
                      .set("cells", cells).set("flushed", r.flushed).set("committed", r.committed));
    }
    Json cyc = Json::array();
    for (const auto& c : cycleRecords_) cyc.push(c);

    Json stalls = Json::array();
    for (auto& s : stallRecords_)
        stalls.push(Json::object().set("cycle", s.cycle).set("consumerDyn", s.consumerDyn).set("consumerIdx", s.consumerIdx)
                        .set("producerDyn", s.producerDyn).set("producerIdx", s.producerIdx).set("reg", s.reg)
                        .set("regName", regName(s.reg)).set("producerStage", s.producerStage).set("loadUse", s.loadUse));
    Json fwds = Json::array();
    for (auto& f : forwardRecords_)
        fwds.push(Json::object().set("cycle", f.cycle).set("producerDyn", f.producerDyn).set("producerIdx", f.producerIdx)
                      .set("consumerDyn", f.consumerDyn).set("consumerIdx", f.consumerIdx).set("reg", f.reg)
                      .set("regName", regName(f.reg)).set("value", f.value).set("path", f.path).set("operand", f.operand)
                      .set("signal", f.signal));

    Json finalRegs = Json::array();
    for (int r = 0; r < 32; ++r) finalRegs.push(regs_.read(r));
    Json initRegs = Json::array();
    {
        RegisterFile tmp;
        for (auto& r : init_.regs) tmp.write(r.first, r.second);
        for (int r = 0; r < 32; ++r) initRegs.push(tmp.read(r));
    }
    Json initMem = Json::array();
    {
        Memory tmp(cfg_.memBytes);
        for (auto& m : init_.mem)
            if (tmp.check(m.first).empty()) tmp.store(m.first, m.second);
        for (uint32_t w = 0; w < tmp.wordCount(); ++w)
            if (tmp.wordAt(w) != 0) initMem.push(Json::array().push(w * 4).push(tmp.wordAt(w)));
    }
    Json finalMem = Json::array();
    for (uint32_t w = 0; w < mem_.wordCount(); ++w)
        if (mem_.wordAt(w) != 0) finalMem.push(Json::array().push(w * 4).push(mem_.wordAt(w)));

    const int ideal = committed_ > 0 ? committed_ + 4 : 0;
    Json stats = Json::object();
    stats.set("cycles", cycles_)
         .set("instructions", committed_)
         .set("stalls", static_cast<int>(stallRecords_.size()))
         .set("loadUseStalls", loadUseStalls_)
         .set("forwards", static_cast<int>(forwardRecords_.size()))
         .set("flushes", flushes_)
         .set("branchesTaken", branchesTaken_)
         .set("jumps", jumps_)
         .set("idealCycles", ideal)
         .set("cpi", committed_ ? static_cast<double>(cycles_) / committed_ : 0.0)
         .set("efficiency", cycles_ ? static_cast<double>(ideal) / cycles_ : 0.0)
         .set("truncated", truncated_);

    o.set("timeline", rows)
     .set("cycles", cyc)
     .set("stallEvents", stalls)
     .set("forwardEvents", fwds)
     .set("flushEvents", flushEvents_)
     .set("memWrites", memWrites_)
     .set("initialRegs", initRegs)
     .set("finalRegs", finalRegs)
     .set("initialMemory", initMem)
     .set("finalMemory", finalMem)
     .set("memBytes", cfg_.memBytes)
     .set("stats", stats)
     .set("runtimeError", error_.empty() ? Json() : Json(error_))
     .set("internalError", internalError_.empty() ? Json() : Json(internalError_));
    return o;
}

}  // namespace mips
