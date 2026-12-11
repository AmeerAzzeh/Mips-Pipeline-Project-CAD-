// Data memory: LW/SW, alignment and bounds checks, final memory state.
#include "TestFramework.h"

using namespace testfw;

TEST(lw_sw_roundtrip) {
    mips::InitialState s;
    s.regs = {{8, 16}};
    s.mem = {{16, 123}, {20, -5}};
    auto r = simulate("lw $t1, 0($t0)\nlw $t2, 4($t0)\nadd $t3, $t1, $t2\nsw $t3, 8($t0)\nsw $t3, -16($t0)\n", true, s);
    EXPECT_EQ(reg(*r, "$t3"), 118);
    EXPECT_EQ(r->cpu->memory().wordAt(6), 118);
    EXPECT_EQ(r->cpu->memory().wordAt(0), 118);
}

TEST(store_happens_in_ma_stage) {
    auto r = simulate("addi $t0, $zero, 5\nsw $t0, 0($zero)\n", true);
    // sw: IF2 RR3 EX4 MA5 -> memory written in cycle 5
    EXPECT_EQ(r->cpu->memory().wordAt(0), 5);
    EXPECT_EQ(r->cpu->rowString(1), std::string(". IF RR EX MA WR"));
}

TEST(unaligned_access_is_reported) {
    auto r = simulate("lw $t0, 2($zero)\n", true);
    EXPECT_TRUE(r->cpu->error().find("Unaligned") != std::string::npos);
}

TEST(out_of_range_access_is_reported) {
    auto r = simulate("sw $t0, 4096($zero)\n", false);
    EXPECT_TRUE(r->cpu->error().find("outside") != std::string::npos);
}

TEST(configurable_memory_size) {
    auto p = mips::Parser::parse("sw $t0, 252($zero)\nsw $t0, 256($zero)\n");
    mips::SimConfig c;
    c.memBytes = 256;
    mips::PipelineCPU cpu(p, c, {});
    cpu.run();
    EXPECT_TRUE(cpu.error().find("Cycle 5") != std::string::npos);  // second store faults in its MA
    EXPECT_EQ(cpu.memory().wordCount(), 64u);
}
