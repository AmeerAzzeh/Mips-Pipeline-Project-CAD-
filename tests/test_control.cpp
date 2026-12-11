// Branches and jumps: predict-not-taken, branch resolved in EX (2 flushed),
// jump resolved in RR (1 flushed), wrong path never commits, loops.
#include "TestFramework.h"

using namespace testfw;

TEST(beq_taken_flushes_two_and_skips_wrong_path) {
    auto r = simulate("addi $t0, $zero, 5\naddi $t1, $zero, 5\nbeq $t0, $t1, equal\naddi $t2, $zero, 100\nequal:\naddi $t3, $zero, 1\n", true);
    EXPECT_EQ(reg(*r, "$t2"), 0);   // wrong-path instruction never commits
    EXPECT_EQ(reg(*r, "$t3"), 1);
    EXPECT_EQ(r->cpu->flushes(), 2);
    EXPECT_EQ(r->cpu->branchesTaken(), 1);
    EXPECT_EQ(r->cpu->committed(), 4);
    // beq: IF3 RR4 EX5 -> wrong path fetched at 4 (I4) and 5 (I5 equal:), target fetched at 6
    EXPECT_EQ(r->cpu->rowString(3), std::string(". . . IF RR FLUSH"));
    EXPECT_EQ(r->cpu->rowString(5), std::string(". . . . . IF RR EX MA WR"));
}

TEST(branch_not_taken_has_no_penalty) {
    auto r = simulate("addi $t0, $zero, 1\nbne $t0, $t0, skip\naddi $t2, $zero, 100\nskip: nop\n", true);
    EXPECT_EQ(reg(*r, "$t2"), 100);
    EXPECT_EQ(r->cpu->flushes(), 0);
    EXPECT_EQ(r->cpu->cycles(), 8);
}

TEST(jump_flushes_one_instruction) {
    auto r = simulate("j skip\naddi $t2, $zero, 100\nskip: addi $t3, $zero, 3\n", false);
    EXPECT_EQ(reg(*r, "$t2"), 0);
    EXPECT_EQ(reg(*r, "$t3"), 3);
    EXPECT_EQ(r->cpu->flushes(), 1);
    EXPECT_EQ(r->cpu->rowString(1), std::string(". IF FLUSH"));
}

TEST(loop_sums_correctly_in_all_modes) {
    const char* src =
        "addi $t0, $zero, 0\naddi $t1, $zero, 5\nloop: add $t0, $t0, $t1\naddi $t1, $t1, -1\n"
        "bne $t1, $zero, loop\nsw $t0, 0($zero)\n";
    int cycles[4];
    for (int m = 0; m < 4; ++m) {
        auto r = simulate(src, m & 1, {}, false, m & 2);
        EXPECT_EQ(reg(*r, "$t0"), 15);
        EXPECT_EQ(r->cpu->memory().wordAt(0), 15);
        EXPECT_EQ(r->cpu->flushes(), 4);  // 4 taken branches x 1 (only sw follows bne; nothing past the end is fetched)
        cycles[m] = r->cpu->cycles();
    }
    EXPECT_TRUE(cycles[1] < cycles[0]);
}

TEST(wrong_path_store_never_writes_memory) {
    auto r = simulate("beq $zero, $zero, out\nsw $t0, 0($zero)\nsw $t0, 4($zero)\nout: nop\n", false, [] {
        mips::InitialState s;
        s.regs = {{8, 99}};
        return s;
    }());
    EXPECT_EQ(r->cpu->memory().wordAt(0), 0);
    EXPECT_EQ(r->cpu->memory().wordAt(1), 0);
}

TEST(infinite_loop_hits_cycle_limit) {
    auto p = mips::Parser::parse("top: j top\n");
    mips::SimConfig c;
    c.maxCycles = 50;
    mips::PipelineCPU cpu(p, c, {});
    cpu.run();
    EXPECT_EQ(cpu.cycles(), 50);
    EXPECT_TRUE(cpu.error().find("cycle limit") != std::string::npos);
}

TEST(branch_to_end_label_exits) {
    auto r = simulate("beq $zero, $zero, end\naddi $t0, $zero, 1\nend:\n", true);
    EXPECT_EQ(reg(*r, "$t0"), 0);
    EXPECT_TRUE(r->cpu->error().empty());
}
