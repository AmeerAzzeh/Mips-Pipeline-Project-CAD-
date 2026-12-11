// High-level entry points shared by the CLI (main.cpp) and the unit tests:
// parse -> (optionally) reorder -> simulate -> JSON.
#include <map>
#include <tuple>

#include "HazardDetection.h"
#include "PipelineCPU.h"
#include "Scheduler.h"

namespace mips {

namespace {

Json diagnosticsToJson(const std::vector<Diagnostic>& d) {
    Json a = Json::array();
    for (auto& e : d) a.push(Json::object().set("line", e.line).set("message", e.message));
    return a;
}

Json programToJson(const Program& p) {
    Json a = Json::array();
    for (const auto& in : p.instrs) {
        Json labels = Json::array();
        for (auto& l : in.labels) labels.push(l);
        Json srcs = Json::array();
        for (int r : in.srcRegs())
            if (r != 0) srcs.push(r);
        a.push(Json::object().set("index", in.index).set("pc", in.index * 4).set("text", in.toString()).set("line", in.line)
                   .set("labels", labels).set("mnemonic", in.mnemonic()).set("category", in.category())
                   .set("dest", in.destReg() > 0 ? Json(in.destReg()) : Json()).set("sources", srcs)
                   .set("target", in.target).set("isLoad", in.isLoad()).set("isStore", in.isStore())
                   .set("isControl", in.isControl()));
    }
    return a;
}

using PairKey = std::tuple<int, int, int>;  // producer, consumer, reg (original indices)

std::map<PairKey, int> stallPairs(const PipelineCPU& cpu, const std::vector<int>& toOrig) {
    std::map<PairKey, int> m;
    for (auto& s : cpu.stallRecords()) m[{toOrig[s.producerIdx], toOrig[s.consumerIdx], s.reg}]++;
    return m;
}

}  // namespace

Json validateSource(const std::string& source, bool split) {
    Program prog = Parser::parse(source);
    Json o = Json::object();
    o.set("ok", prog.ok()).set("errors", diagnosticsToJson(prog.errors)).set("warnings", diagnosticsToJson(prog.warnings));
    if (prog.ok()) {
        o.set("program", programToJson(prog)).set("dependencies", dependenciesToJson(analyzeDependencies(prog, split)));
    }
    return o;
}

Json runEngine(const std::string& source, const SimConfig& cfg, const InitialState& init) {
    Program original = Parser::parse(source);
    if (!original.ok()) {
        Json o = Json::object();
        o.set("ok", false).set("errors", diagnosticsToJson(original.errors)).set("warnings", diagnosticsToJson(original.warnings));
        return o;
    }

    Program executed = original;
    std::vector<int> toOrig;
    for (size_t k = 0; k < original.size(); ++k) toOrig.push_back(static_cast<int>(k));
    Json reorderJson;
    ScheduleResult sched;
    if (cfg.reorder) {
        sched = Scheduler::schedule(original, cfg.forwarding, cfg.splitRegisterFile);
        executed = sched.program;
        toOrig = sched.order;
    }

    PipelineCPU cpu(executed, cfg, init);
    cpu.run();

    if (cfg.reorder) {
        SimConfig baseCfg = cfg;
        baseCfg.reorder = false;
        PipelineCPU base(original, baseCfg, init);
        base.run();
        std::vector<int> identity;
        for (size_t k = 0; k < original.size(); ++k) identity.push_back(static_cast<int>(k));
        auto before = stallPairs(base, identity);
        auto after = stallPairs(cpu, toOrig);
        Json eliminated = Json::array(), remaining = Json::array();
        for (auto& kv : before) {
            int a = after.count(kv.first) ? after[kv.first] : 0;
            if (a < kv.second)
                eliminated.push(Json::object().set("producerIdx", std::get<0>(kv.first)).set("consumerIdx", std::get<1>(kv.first))
                                    .set("reg", std::get<2>(kv.first)).set("regName", regName(std::get<2>(kv.first)))
                                    .set("before", kv.second).set("after", a));
        }
        for (auto& kv : after)
            remaining.push(Json::object().set("producerIdx", std::get<0>(kv.first)).set("consumerIdx", std::get<1>(kv.first))
                               .set("reg", std::get<2>(kv.first)).set("regName", regName(std::get<2>(kv.first)))
                               .set("stalls", kv.second));
        bool sameState = base.registers().values() == cpu.registers().values();
        for (uint32_t w = 0; w < base.memory().wordCount() && sameState; ++w)
            sameState = base.memory().wordAt(w) == cpu.memory().wordAt(w);

        Json moves = Json::array();
        for (auto& mv : sched.moves) {
            Json above = Json::array();
            for (int k : mv.movedAbove) above.push(k);
            moves.push(Json::object().set("origIndex", mv.origIndex).set("newIndex", mv.newIndex).set("text", mv.text)
                           .set("movedAbove", above).set("reason", mv.reason));
        }
        Json notes = Json::array();
        for (auto& n : sched.notes) notes.push(n);
        Json order = Json::array();
        for (int k : sched.order) order.push(k);
        Json edges = Json::array();
        for (size_t e = 0; e < sched.edges.size(); ++e)
            edges.push(Json::array().push(sched.edges[e].first).push(sched.edges[e].second).push(sched.edgeKinds[e]));
        Json blocks = Json::array();
        for (auto& b : sched.blocks) blocks.push(Json::array().push(b.first).push(b.second));

        reorderJson = Json::object();
        reorderJson.set("changed", sched.changed)
            .set("order", order)
            .set("moves", moves)
            .set("notes", notes)
            .set("originalProgram", programToJson(original))
            .set("originalSource", original.toSource())
            .set("newSource", executed.toSource())
            .set("estimatedOriginalCycles", sched.estimatedOriginalCycles)
            .set("estimatedNewCycles", sched.estimatedNewCycles)
            .set("originalCycles", base.cycles())
            .set("originalStalls", base.stalls())
            .set("cyclesSaved", base.cycles() - cpu.cycles())
            .set("stallsSaved", base.stalls() - cpu.stalls())
            .set("eliminated", eliminated)
            .set("remaining", remaining)
            .set("stateVerified", sameState)
            .set("edges", edges)
            .set("blocks", blocks);
    }

    Json o = cpu.toJson();
    Json toOrigJson = Json::array();
    for (int k : toOrig) toOrigJson.push(k);
    o.set("ok", true)
     .set("config", Json::object().set("forwarding", cfg.forwarding).set("reorder", cfg.reorder)
                        .set("splitRegisterFile", cfg.splitRegisterFile).set("memBytes", cfg.memBytes)
                        .set("maxCycles", cfg.maxCycles))
     .set("program", programToJson(executed))
     .set("toOriginal", toOrigJson)
     .set("dependencies", dependenciesToJson(analyzeDependencies(executed, cfg.splitRegisterFile)))
     .set("warnings", diagnosticsToJson(original.warnings))
     .set("errors", Json::array())
     .set("reorder", reorderJson);
    return o;
}

}  // namespace mips
