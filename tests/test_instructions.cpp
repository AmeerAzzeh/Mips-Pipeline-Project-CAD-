// Instruction semantics: arithmetic, logical, immediate, shifts, compare,
// register $zero protection and parser validation.
#include "TestFramework.h"

using namespace testfw;

static mips::InitialState regsInit(std::vector<std::pair<int, int32_t>> r) {
    mips::InitialState s;
    s.regs = std::move(r);
    return s;
}

TEST(arithmetic_instructions) {
    auto r = simulate(
        "addi $t0, $zero, 7\n"
        "addi $t1, $zero, -3\n"
        "add  $t2, $t0, $t1\n"
        "sub  $t3, $t0, $t1\n"
        "mul  $t4, $t0, $t1\n"
        "addi $t5, $t0, 0x10\n", true);
    EXPECT_EQ(reg(*r, "$t2"), 4);
    EXPECT_EQ(reg(*r, "$t3"), 10);
    EXPECT_EQ(reg(*r, "$t4"), -21);
    EXPECT_EQ(reg(*r, "$t5"), 23);
}

TEST(arithmetic_wraps_without_trap) {
    auto r = simulate("add $t2, $t0, $t1\n", false, regsInit({{8, 2147483647}, {9, 1}}));
    EXPECT_EQ(reg(*r, "$t2"), static_cast<int>(-2147483647 - 1));
}

TEST(logical_instructions) {
    auto r = simulate(
        "and  $t2, $t0, $t1\n"
        "or   $t3, $t0, $t1\n"
        "xor  $t4, $t0, $t1\n"
        "nor  $t5, $t0, $t1\n"
        "andi $t6, $t0, 0xF0\n"
        "ori  $t7, $t0, 0x100\n"
        "xori $s0, $t0, 0xFF\n", false, regsInit({{8, 0xCC}, {9, 0xAA}}));
    EXPECT_EQ(reg(*r, "$t2"), 0x88);
    EXPECT_EQ(reg(*r, "$t3"), 0xEE);
    EXPECT_EQ(reg(*r, "$t4"), 0x66);
    EXPECT_EQ(reg(*r, "$t5"), ~0xEE);
    EXPECT_EQ(reg(*r, "$t6"), 0xC0);
    EXPECT_EQ(reg(*r, "$t7"), 0x1CC);
    EXPECT_EQ(reg(*r, "$s0"), 0x33);
}

TEST(immediate_zero_extension_for_logical) {
    auto r = simulate("ori $t1, $zero, 0xFFFF\nandi $t2, $t0, 65535\n", true, regsInit({{8, -1}}));
    EXPECT_EQ(reg(*r, "$t1"), 0xFFFF);
    EXPECT_EQ(reg(*r, "$t2"), 0xFFFF);
}

TEST(shift_instructions) {
    auto r = simulate(
        "sll $t1, $t0, 4\n"
        "srl $t2, $t3, 28\n"
        "sra $t4, $t3, 28\n"
        "sra $t5, $t0, 1\n", true, regsInit({{8, 3}, {11, static_cast<int32_t>(0x80000000u)}}));
    EXPECT_EQ(reg(*r, "$t1"), 48);
    EXPECT_EQ(reg(*r, "$t2"), 8);
    EXPECT_EQ(reg(*r, "$t4"), -8);
    EXPECT_EQ(reg(*r, "$t5"), 1);
}

TEST(compare_instructions) {
    auto r = simulate(
        "slt  $t2, $t0, $t1\n"
        "slt  $t3, $t1, $t0\n"
        "slti $t4, $t0, 0\n"
        "slti $t5, $t1, -100\n", false, regsInit({{8, -5}, {9, 3}}));
    EXPECT_EQ(reg(*r, "$t2"), 1);
    EXPECT_EQ(reg(*r, "$t3"), 0);
    EXPECT_EQ(reg(*r, "$t4"), 1);
    EXPECT_EQ(reg(*r, "$t5"), 0);
}

TEST(register_zero_protection) {
    auto r = simulate(
        "addi $zero, $zero, 55\n"
        "add  $t0, $zero, $zero\n"
        "lw   $zero, 0($zero)\n"
        "addi $t1, $zero, 1\n", true);
    EXPECT_EQ(reg(*r, "$zero"), 0);
    EXPECT_EQ(reg(*r, "$t0"), 0);
    EXPECT_EQ(reg(*r, "$t1"), 1);
    // Writing $zero creates no dependency and no stall
    EXPECT_EQ(r->cpu->stalls(), 0);
}

TEST(nop_does_nothing) {
    auto r = simulate("nop\nnop\n", false);
    EXPECT_EQ(r->cpu->cycles(), 6);
    EXPECT_EQ(r->cpu->committed(), 2);
}

TEST(register_names_and_numbers) {
    EXPECT_EQ(mips::Parser::parseRegister("$zero"), 0);
    EXPECT_EQ(mips::Parser::parseRegister("$0"), 0);
    EXPECT_EQ(mips::Parser::parseRegister("$t0"), 8);
    EXPECT_EQ(mips::Parser::parseRegister("$T9"), 25);
    EXPECT_EQ(mips::Parser::parseRegister("$s7"), 23);
    EXPECT_EQ(mips::Parser::parseRegister("$sp"), 29);
    EXPECT_EQ(mips::Parser::parseRegister("$ra"), 31);
    EXPECT_EQ(mips::Parser::parseRegister("$31"), 31);
    EXPECT_EQ(mips::Parser::parseRegister("$32"), -1);
    EXPECT_EQ(mips::Parser::parseRegister("t0"), -1);
}

TEST(parser_reports_errors_with_lines) {
    auto p = mips::Parser::parse("add $t0, $t1, $t2\nad $t0, $t1, $t2\naddi $t0, $t1\nlw $t0, 4[$t1]\naddi $t0, $t1, 40000\nbeq $t0, $t1, nowhere\nadd $t0, $t1, $t99\n");
    EXPECT_EQ(p.errors.size(), static_cast<size_t>(6));
    EXPECT_EQ(p.errors[0].line, 2);
    EXPECT_TRUE(p.errors[0].message.find("Did you mean 'add'") != std::string::npos);
    EXPECT_EQ(p.errors[1].line, 3);
    EXPECT_EQ(p.errors[2].line, 4);
    EXPECT_EQ(p.errors[3].line, 5);
    EXPECT_EQ(p.errors[4].line, 6);
    EXPECT_EQ(p.errors[5].line, 7);
}

TEST(parser_comments_labels_hex) {
    auto p = mips::Parser::parse("# full comment\nstart: addi $t0, $zero, 0x1F # trailing\n\nloop:\n  lw $t1, -4( $sp )\n  j start\nend:\n");
    EXPECT_TRUE(p.ok());
    EXPECT_EQ(p.size(), static_cast<size_t>(3));
    EXPECT_EQ(p.instrs[0].imm, 31);
    EXPECT_EQ(p.instrs[1].imm, -4);
    EXPECT_EQ(p.instrs[1].rs, 29);
    EXPECT_EQ(p.labels["loop"], 1);
    EXPECT_EQ(p.labels["end"], 3);
    EXPECT_EQ(p.instrs[2].target, 0);
    EXPECT_EQ(p.instrs[1].toString(), std::string("lw $t1, -4($sp)"));
}
