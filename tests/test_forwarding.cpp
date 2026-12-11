// Forwarding unit: paths, priority, load-use stall, real value delivery.
#include "TestFramework.h"

using namespace testfw;

TEST(lecture_add_sub_forwarding_ex_ma_to_ex) {
    mips::InitialState s;
    s.regs = {{8, 5}, {9, 7}, {11, 2}};
    auto r = simulate("add $s0, $t0, $t1\nsub $t2, $s0, $t3\n", true, s);
    EXPECT_EQ(r->cpu->cycles(), 6);
    EXPECT_EQ(r->cpu->stalls(), 0);
    EXPECT_EQ(r->cpu->forwards(), 1);
    auto& f = r->cpu->forwardRecords()[0];
    EXPECT_EQ(f.path, std::string("EX/MA → EX"));
    EXPECT_EQ(f.signal, std::string("10"));
    EXPECT_EQ(f.value, 12);
    EXPECT_EQ(reg(*r, "$t2"), 10);  // 12 - 2: the forwarded value really reached the ALU
}

TEST(load_use_requires_one_stall_with_forwarding) {
    mips::InitialState s;
    s.regs = {{9, 8}, {11, 1}};
    s.mem = {{8, 41}};
    auto r = simulate("lw $t0, 0($t1)\nadd $t2, $t0, $t3\n", true, s);
    EXPECT_EQ(r->cpu->stalls(), 1);
    EXPECT_TRUE(r->cpu->stallRecords()[0].loadUse);
    EXPECT_EQ(r->cpu->cycles(), 7);
    EXPECT_EQ(r->cpu->rowString(1), std::string(". IF STALL RR EX MA WR"));
    EXPECT_EQ(r->cpu->forwards(), 1);
    EXPECT_EQ(r->cpu->forwardRecords()[0].path, std::string("MA/WR → EX"));
    EXPECT_EQ(reg(*r, "$t2"), 42);
}

TEST(load_use_without_forwarding_three_stalls) {
    auto r = simulate("lw $t0, 0($t1)\nadd $t2, $t0, $t3\n", false);
    EXPECT_EQ(r->cpu->stalls(), 3);
}

TEST(lecture_seven_instructions_forwarding_13_cycles) {
    mips::InitialState s;
    s.mem = {{0, 10}, {4, 20}, {8, 30}};
    auto r = simulate("lw $t1, 0($t0)\nlw $t2, 4($t0)\nadd $t3, $t1, $t2\nsw $t3, 12($t0)\nlw $t4, 8($t0)\nadd $t5, $t1, $t4\nsw $t5, 16($t0)\n", true, s);
    EXPECT_EQ(r->cpu->cycles(), 13);
    EXPECT_EQ(r->cpu->stalls(), 2);
    EXPECT_EQ(r->cpu->rowString(2), std::string(". . IF STALL RR EX MA WR"));
    EXPECT_EQ(r->cpu->rowString(3), std::string(". . . . IF RR EX MA WR"));
    EXPECT_EQ(r->cpu->memory().wordAt(3), 30);
    EXPECT_EQ(r->cpu->memory().wordAt(4), 40);
}

TEST(forwarding_priority_newest_value_wins) {
    auto r = simulate("addi $t0, $zero, 1\naddi $t0, $zero, 2\nadd $t1, $t0, $t0\n", true);
    EXPECT_EQ(reg(*r, "$t1"), 4);
    bool sawExMa = false;
    for (auto& f : r->cpu->forwardRecords())
        if (f.consumerIdx == 2) {
            EXPECT_EQ(f.signal, std::string("10"));
            EXPECT_EQ(f.producerIdx, 1);
            sawExMa = true;
        }
    EXPECT_TRUE(sawExMa);
}

TEST(forwarding_ma_wr_path_and_register_bypass) {
    auto r = simulate("addi $t0, $zero, 9\nnop\nadd $t1, $t0, $zero\nadd $t2, $t0, $zero\n", true);
    EXPECT_EQ(reg(*r, "$t1"), 9);
    EXPECT_EQ(reg(*r, "$t2"), 9);
    EXPECT_EQ(r->cpu->forwardRecords()[0].path, std::string("MA/WR → EX"));
    EXPECT_EQ(r->cpu->forwardRecords()[1].path, std::string("WR → RR"));
    EXPECT_EQ(r->cpu->stalls(), 0);
}

TEST(forwarding_to_store_data_and_branch) {
    mips::InitialState s;
    auto r = simulate("addi $t0, $zero, 77\nsw $t0, 8($zero)\naddi $t1, $zero, 77\nbeq $t0, $t1, done\naddi $t2, $zero, 1\ndone: nop\n", true, s);
    EXPECT_EQ(r->cpu->memory().wordAt(2), 77);
    EXPECT_EQ(reg(*r, "$t2"), 0);
    EXPECT_EQ(r->cpu->stalls(), 0);
}
