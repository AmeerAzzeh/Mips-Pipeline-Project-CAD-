// RAW detection, stall counts and pipeline timing (lecture reference cases).
#include "TestFramework.h"

using namespace testfw;

static const char* kLecture7 =
    "lw  $t1, 0($t0)\n"
    "lw  $t2, 4($t0)\n"
    "add $t3, $t1, $t2\n"
    "sw  $t3, 12($t0)\n"
    "lw  $t4, 8($t0)\n"
    "add $t5, $t1, $t4\n"
    "sw  $t5, 16($t0)\n";

static mips::InitialState lectureMem() {
    mips::InitialState s;
    s.mem = {{0, 10}, {4, 20}, {8, 30}};
    return s;
}

TEST(lecture_add_sub_no_forwarding_three_stalls) {
    // Slide 2: sub must wait until add has written $s0 -> 3 stall cycles, 9 cycles.
    auto r = simulate("add $s0, $t0, $t1\nsub $t2, $s0, $t3\n", false);
    EXPECT_EQ(r->cpu->cycles(), 9);
    EXPECT_EQ(r->cpu->stalls(), 3);
    EXPECT_EQ(r->cpu->rowString(1), std::string(". IF STALL STALL STALL RR EX MA WR"));
}

TEST(lecture_seven_instructions_no_prevention_23_cycles) {
    // Slide 13: "WITH NO prevention TECHNIQUES" -> 23 cycles.
    auto r = simulate(kLecture7, false, lectureMem());
    EXPECT_EQ(r->cpu->cycles(), 23);
    EXPECT_EQ(r->cpu->stalls(), 12);
    EXPECT_EQ(r->cpu->rowString(2), std::string(". . IF STALL STALL STALL RR EX MA WR"));
    EXPECT_EQ(r->cpu->rowString(3), std::string(". . . . . . IF STALL STALL STALL RR EX MA WR"));
    EXPECT_EQ(r->cpu->rowString(4), std::string(". . . . . . . . . . IF RR EX MA WR"));
    EXPECT_EQ(r->cpu->rowString(6), std::string(". . . . . . . . . . . . . . . IF STALL STALL STALL RR EX MA WR"));
}

TEST(raw_distance_controls_stalls_without_forwarding) {
    // distance 2 -> 2 stalls, distance 3 -> 1 stall, distance 4 -> 0 stalls
    auto d2 = simulate("add $t0, $t1, $t2\nnop\nadd $t3, $t0, $t0\n", false);
    EXPECT_EQ(d2->cpu->stalls(), 2);
    auto d3 = simulate("add $t0, $t1, $t2\nnop\nnop\nadd $t3, $t0, $t0\n", false);
    EXPECT_EQ(d3->cpu->stalls(), 1);
    auto d4 = simulate("add $t0, $t1, $t2\nnop\nnop\nnop\nadd $t3, $t0, $t0\n", false);
    EXPECT_EQ(d4->cpu->stalls(), 0);
}

TEST(split_register_file_option_saves_one_stall) {
    auto r = simulate("add $s0, $t0, $t1\nsub $t2, $s0, $t3\n", false, {}, true);
    EXPECT_EQ(r->cpu->stalls(), 2);
}

TEST(static_dependency_analysis) {
    auto p = mips::Parser::parse("add $t0, $t1, $t2\nsub $t1, $t0, $t3\nadd $t0, $t4, $t5\nlw $t6, 0($t0)\nadd $t7, $t6, $t0\n");
    auto deps = mips::analyzeDependencies(p, false);
    int raw = 0, war = 0, waw = 0;
    bool loadUse = false;
    for (auto& d : deps) {
        if (d.type == "RAW") ++raw;
        if (d.type == "WAR") ++war;
        if (d.type == "WAW") ++waw;
        if (d.type == "RAW" && d.first == 3 && d.second == 4) {
            loadUse = true;
            EXPECT_EQ(d.stallsForwarding, 1);
            EXPECT_EQ(d.stallsNoForwarding, 3);
        }
    }
    EXPECT_EQ(raw, 4);  // I1->I2 t0, I3->I4 t0, I4->I5 t6, I3->I5 t0
    EXPECT_EQ(war, 2);  // I1 reads t1 / I2 writes t1 ; I2 reads t0 / I3 writes t0
    EXPECT_EQ(waw, 1);  // I1 and I3 write t0
    EXPECT_TRUE(loadUse);
}

TEST(war_and_waw_never_stall) {
    auto r = simulate("add $t0, $t1, $t2\nadd $t1, $t3, $t4\nadd $t0, $t5, $t6\n", false);
    EXPECT_EQ(r->cpu->stalls(), 0);
    EXPECT_EQ(r->cpu->cycles(), 7);
}
