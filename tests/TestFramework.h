// Tiny self-contained test framework (no external dependencies).
#pragma once
#include <functional>
#include <memory>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "PipelineCPU.h"
#include "Scheduler.h"

namespace testfw {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

struct Registrar {
    Registrar(const std::string& n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};

struct Failure {
    std::string msg;
};

inline int& checks() {
    static int c = 0;
    return c;
}

template <typename A, typename B>
void expectEq(const A& a, const B& b, const char* ea, const char* eb, const char* file, int line) {
    ++checks();
    if (!(a == b)) {
        std::ostringstream os;
        os << file << ":" << line << ": expected " << ea << " == " << eb << " but got [" << a << "] vs [" << b << "]";
        throw Failure{os.str()};
    }
}
inline void expectTrue(bool c, const char* e, const char* file, int line) {
    ++checks();
    if (!c) {
        std::ostringstream os;
        os << file << ":" << line << ": expected true: " << e;
        throw Failure{os.str()};
    }
}

// ---- helpers used by the tests -------------------------------------------
struct Run {
    mips::Program prog;
    mips::SimConfig cfg;
    mips::InitialState init;
    std::unique_ptr<mips::PipelineCPU> cpu;
};

inline std::unique_ptr<Run> simulate(const std::string& src, bool fwd, mips::InitialState init = {},
                                     bool split = false, bool reorder = false) {
    auto r = std::make_unique<Run>();
    r->prog = mips::Parser::parse(src);
    if (!r->prog.ok()) throw Failure{"parse error: " + r->prog.errors[0].message};
    if (reorder) r->prog = mips::Scheduler::schedule(r->prog, fwd, split).program;
    r->cfg.forwarding = fwd;
    r->cfg.splitRegisterFile = split;
    r->init = init;
    r->cpu = std::make_unique<mips::PipelineCPU>(r->prog, r->cfg, r->init);
    r->cpu->run();
    if (!r->cpu->internalError().empty()) throw Failure{"internal error: " + r->cpu->internalError()};
    return r;
}

inline int reg(const Run& r, const std::string& name) {
    return r.cpu->registers().read(mips::Parser::parseRegister(name));
}

}  // namespace testfw

#define TFW_CAT2(a, b) a##b
#define TFW_CAT(a, b) TFW_CAT2(a, b)
#define TEST(name)                                                                 \
    static void name();                                                            \
    static testfw::Registrar TFW_CAT(reg_, name)(#name, name);                     \
    static void name()
#define EXPECT_EQ(a, b) testfw::expectEq((a), (b), #a, #b, __FILE__, __LINE__)
#define EXPECT_TRUE(c) testfw::expectTrue((c), #c, __FILE__, __LINE__)
