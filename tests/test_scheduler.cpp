// Instruction reordering: lecture example, dependency safety, memory
// aliasing, timing-model agreement and architectural-state preservation.
#include <random>

#include "TestFramework.h"

using namespace testfw;

static const char* kLecture7 =
    "lw  $t1, 0($t0)\nlw  $t2, 4($t0)\nadd $t3, $t1, $t2\nsw  $t3, 12($t0)\n"
    "lw  $t4, 8($t0)\nadd $t5, $t1, $t4\nsw  $t5, 16($t0)\n";

TEST(lecture_reordering_with_forwarding_moves_third_lw_up) {
    auto p = mips::Parser::parse(kLecture7);
    auto s = mips::Scheduler::schedule(p, true, false);
    EXPECT_TRUE(s.changed);
    std::vector<int> expected = {0, 1, 4, 2, 3, 5, 6};  // slide 17
    EXPECT_TRUE(s.order == expected);
    mips::InitialState init;
    init.mem = {{0, 10}, {4, 20}, {8, 30}};
    auto r = simulate(kLecture7, true, init, false, true);
    EXPECT_EQ(r->cpu->cycles(), 11);  // two fewer than forwarding alone (13)
    EXPECT_EQ(r->cpu->stalls(), 0);
    EXPECT_EQ(r->cpu->memory().wordAt(3), 30);
    EXPECT_EQ(r->cpu->memory().wordAt(4), 40);
}

TEST(lecture_reordered_code_without_forwarding_19_cycles) {
    // Slide 19 runs the slide-17 order with no forwarding.
    auto r = simulate("lw $t1, 0($t0)\nlw $t2, 4($t0)\nlw $t4, 8($t0)\nadd $t3, $t1, $t2\nsw $t3, 12($t0)\nadd $t5, $t1, $t4\nsw $t5, 16($t0)\n", false);
    EXPECT_EQ(r->cpu->cycles(), 19);
    EXPECT_EQ(r->cpu->rowString(3), std::string(". . . IF STALL STALL RR EX MA WR"));
}

TEST(reordering_without_forwarding_beats_original) {
    auto base = simulate(kLecture7, false);
    auto re = simulate(kLecture7, false, {}, false, true);
    EXPECT_TRUE(re->cpu->cycles() < base->cpu->cycles());
}

TEST(scheduler_respects_memory_aliasing) {
    // sw to 0($t0) and lw from 0($t1): different bases may alias -> keep order.
    auto p = mips::Parser::parse("lw $t2, 0($t5)\nadd $t3, $t2, $t2\nsw $t3, 0($t0)\nlw $t4, 0($t1)\nadd $t6, $t4, $t4\n");
    EXPECT_TRUE(mips::Scheduler::mayAlias(p, 2, 3));
    auto s = mips::Scheduler::schedule(p, true, false);
    int posSw = -1, posLw = -1;
    for (int k = 0; k < 5; ++k) {
        if (s.order[k] == 2) posSw = k;
        if (s.order[k] == 3) posLw = k;
    }
    EXPECT_TRUE(posSw < posLw);
}

TEST(scheduler_same_base_different_offset_is_independent) {
    auto p = mips::Parser::parse("sw $t3, 12($t0)\nlw $t4, 8($t0)\n");
    EXPECT_TRUE(!mips::Scheduler::mayAlias(p, 0, 1));
    auto q = mips::Parser::parse("sw $t3, 12($t0)\naddi $t0, $t0, 4\nlw $t4, 8($t0)\n");
    EXPECT_TRUE(mips::Scheduler::mayAlias(q, 0, 2));
}

TEST(scheduler_reports_when_no_reordering_possible) {
    auto p = mips::Parser::parse("add $t0, $t1, $t2\nadd $t3, $t0, $t1\nadd $t4, $t3, $t0\n");
    auto s = mips::Scheduler::schedule(p, false, false);
    EXPECT_TRUE(!s.changed);
    EXPECT_TRUE(!s.notes.empty());
}

TEST(scheduler_keeps_branches_and_labels_in_place) {
    const char* src = "addi $t0, $zero, 3\nloop: lw $t1, 0($zero)\nadd $t2, $t1, $t1\naddi $t3, $zero, 9\naddi $t0, $t0, -1\nbne $t0, $zero, loop\nsw $t2, 4($zero)\n";
    auto p = mips::Parser::parse(src);
    auto s = mips::Scheduler::schedule(p, true, false);
    EXPECT_EQ(s.program.instrs[5].mnemonic(), std::string("bne"));
    EXPECT_EQ(s.program.instrs[1].labels.size(), static_cast<size_t>(1));
    EXPECT_EQ(s.program.instrs[5].target, 1);
}

// --------------------------------------------------------------- random tests
static std::string randomProgram(std::mt19937& rng, int len, bool withBranches) {
    const char* regs[] = {"$t0", "$t1", "$t2", "$t3", "$t4", "$s0", "$s1"};
    auto R = [&]() { return std::string(regs[rng() % 7]); };
    std::ostringstream os;
    int label = 0;
    for (int k = 0; k < len; ++k) {
        int kind = rng() % (withBranches ? 9 : 8);
        switch (kind) {
            case 0: os << "add " << R() << ", " << R() << ", " << R() << "\n"; break;
            case 1: os << "sub " << R() << ", " << R() << ", " << R() << "\n"; break;
            case 2: os << "addi " << R() << ", " << R() << ", " << static_cast<int>(rng() % 50) - 25 << "\n"; break;
            case 3: os << "lw " << R() << ", " << (rng() % 8) * 4 << "($zero)\n"; break;
            case 4: os << "sw " << R() << ", " << (rng() % 8) * 4 << "($zero)\n"; break;
            case 5: os << "and " << R() << ", " << R() << ", " << R() << "\n"; break;
            case 6: os << "sll " << R() << ", " << R() << ", " << rng() % 4 << "\n"; break;
            case 7: os << "slt " << R() << ", " << R() << ", " << R() << "\n"; break;
            case 8:
                os << (rng() % 2 ? "beq " : "bne ") << R() << ", " << R() << ", L" << label << "\n";
                os << "addi " << R() << ", " << R() << ", 1\n";
                os << "L" << label++ << ":\n";
                break;
        }
    }
    return os.str();
}

// Simple non-pipelined reference interpreter (golden model).
static void reference(const mips::Program& p, mips::InitialState init, std::vector<int32_t>& regsOut, std::vector<int32_t>& memOut) {
    mips::RegisterFile rf;
    mips::Memory mem(1024);
    for (auto& r : init.regs) rf.write(r.first, r.second);
    for (auto& m : init.mem) mem.store(m.first, m.second);
    int pc = 0, steps = 0;
    while (pc < static_cast<int>(p.size()) && steps++ < 100000) {
        const auto& in = p.instrs[pc];
        int32_t a = rf.read(in.rs), b = rf.read(in.rt);
        uint32_t ua = a, ub = b;
        int next = pc + 1;
        switch (in.op) {
            case mips::Op::ADD: rf.write(in.rd, static_cast<int32_t>(ua + ub)); break;
            case mips::Op::SUB: rf.write(in.rd, static_cast<int32_t>(ua - ub)); break;
            case mips::Op::ADDI: rf.write(in.rt, static_cast<int32_t>(ua + static_cast<uint32_t>(in.imm))); break;
            case mips::Op::AND: rf.write(in.rd, a & b); break;
            case mips::Op::SLL: rf.write(in.rd, static_cast<int32_t>(ub << in.shamt)); break;
            case mips::Op::SLT: rf.write(in.rd, a < b); break;
            case mips::Op::LW: rf.write(in.rt, mem.load(a + in.imm)); break;
            case mips::Op::SW: mem.store(a + in.imm, b); break;
            case mips::Op::BEQ: if (a == b) next = in.target; break;
            case mips::Op::BNE: if (a != b) next = in.target; break;
            case mips::Op::J: next = in.target; break;
            default: break;
        }
        pc = next;
    }
    regsOut.assign(rf.values().begin(), rf.values().end());
    memOut.clear();
    for (uint32_t w = 0; w < mem.wordCount(); ++w) memOut.push_back(mem.wordAt(w));
}

TEST(all_modes_match_reference_on_random_programs) {
    std::mt19937 rng(12345);
    for (int iter = 0; iter < 300; ++iter) {
        bool branches = iter % 2 == 1;
        std::string src = randomProgram(rng, 6 + iter % 14, branches);
        mips::InitialState init;
        for (int r = 8; r <= 17; ++r) init.regs.push_back({r, static_cast<int32_t>(rng() % 100)});
        for (int w = 0; w < 8; ++w) init.mem.push_back({static_cast<uint32_t>(w * 4), static_cast<int32_t>(rng() % 100)});
        auto prog = mips::Parser::parse(src);
        EXPECT_TRUE(prog.ok());
        std::vector<int32_t> refRegs, refMem;
        reference(prog, init, refRegs, refMem);
        for (int mode = 0; mode < 8; ++mode) {
            bool fwd = mode & 1, reorder = mode & 2, split = mode & 4;
            auto r = simulate(src, fwd, init, split, reorder);
            std::vector<int32_t> regs(r->cpu->registers().values().begin(), r->cpu->registers().values().end());
            std::vector<int32_t> mem;
            for (uint32_t w = 0; w < r->cpu->memory().wordCount(); ++w) mem.push_back(r->cpu->memory().wordAt(w));
            if (regs != refRegs || mem != refMem)
                throw Failure{"state mismatch (mode " + std::to_string(mode) + ") for program:\n" + src};
            EXPECT_TRUE(r->cpu->error().empty());
        }
    }
}

TEST(timing_model_matches_simulator_on_straight_line_code) {
    std::mt19937 rng(777);
    for (int iter = 0; iter < 200; ++iter) {
        std::string src = randomProgram(rng, 4 + iter % 16, false);
        auto prog = mips::Parser::parse(src);
        for (int mode = 0; mode < 4; ++mode) {
            bool fwd = mode & 1, split = mode & 2;
            auto est = mips::estimateTiming(prog.instrs, fwd, split);
            auto r = simulate(src, fwd, {}, split, false);
            if (est.cycles != r->cpu->cycles() || est.stalls != r->cpu->stalls())
                throw Failure{"timing mismatch mode " + std::to_string(mode) + ": est " + std::to_string(est.cycles) + " sim " +
                              std::to_string(r->cpu->cycles()) + "\n" + src};
        }
    }
}

TEST(reordering_never_increases_cycles) {
    std::mt19937 rng(4242);
    for (int iter = 0; iter < 150; ++iter) {
        std::string src = randomProgram(rng, 5 + iter % 15, false);
        for (int fwd = 0; fwd < 2; ++fwd) {
            auto a = simulate(src, fwd, {}, false, false);
            auto b = simulate(src, fwd, {}, false, true);
            EXPECT_TRUE(b->cpu->cycles() <= a->cpu->cycles());
        }
    }
}
