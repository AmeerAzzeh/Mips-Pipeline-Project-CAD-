/* Built-in example programs (with suitable initial registers / memory)
   and the instruction-set reference data. */
(function () {
  "use strict";
  // Register numbers: $t0..$t7 = 8..15, $s0..$s7 = 16..23, $t8 = 24, $t9 = 25
  const EXAMPLES = [
    {
      id: "ex1", name: "1 · Simple Arithmetic (RAW chain)",
      code: "# Example 1: simple arithmetic with a RAW dependency chain\nadd $s0, $t0, $t1\nsub $s1, $s0, $t2\nand $s2, $s1, $t3\nor  $s3, $s2, $t4\n",
      regs: { 8: 5, 9: 7, 10: 3, 11: 15, 12: 16 }, mem: {},
    },
    {
      id: "ex2", name: "2 · Immediate RAW Dependencies",
      code: "# Example 2: immediates feeding later instructions\naddi $t0, $zero, 10\naddi $t1, $zero, 20\nadd  $t2, $t0, $t1\nsub  $t3, $t2, $t0\n",
      regs: {}, mem: {},
    },
    {
      id: "ex3", name: "3 · Load-Use Hazard",
      code: "# Example 3: load-use hazard (1 stall even WITH forwarding)\nlw  $t0, 0($t1)\nadd $t2, $t0, $t3\n",
      regs: { 9: 8, 11: 100 }, mem: { 8: 42 },
    },
    {
      id: "ex4", name: "4 · Lecture: a=b+e; c=b+f (reordering)",
      code: "# Example 4 (lecture slides 11-21): a = b + e; c = b + f;\n# variables are addressed as offsets from $t0\nlw  $t1, 0($t0)     # load b\nlw  $t2, 4($t0)     # load e\nadd $t3, $t1, $t2   # b + e\nsw  $t3, 12($t0)    # store a\nlw  $t4, 8($t0)     # load f\nadd $t5, $t1, $t4   # b + f\nsw  $t5, 16($t0)    # store c\n",
      regs: { 8: 64 }, mem: { 64: 10, 68: 20, 72: 30 },
    },
    {
      id: "ex5", name: "5 · Branch Instructions (BEQ taken)",
      code: "# Example 5: taken branch -> wrong-path instructions are flushed\naddi $t0, $zero, 5\naddi $t1, $zero, 5\nbeq  $t0, $t1, equal\naddi $t2, $zero, 100   # skipped (never commits)\nequal:\naddi $t3, $zero, 1\n",
      regs: {}, mem: {},
    },
    {
      id: "ex6", name: "6 · Multiple Dependencies",
      code: "# Example 6: one value consumed by several later instructions\nadd $t0, $t1, $t2\nadd $t3, $t0, $t4\nsub $t5, $t3, $t0\nand $t6, $t5, $t3\n",
      regs: { 9: 10, 10: 20, 12: 5 }, mem: {},
    },
    {
      id: "lec1", name: "Lecture · add → sub forwarding (slides 1-7)",
      code: "# Lecture slides 1-7: sub uses the sum produced by add\nadd $s0, $t0, $t1   # t0 + t1 -> s0\nsub $t2, $s0, $t3   # s0 - t3 -> t2\n",
      regs: { 8: 5, 9: 7, 11: 2 }, mem: {},
    },
    {
      id: "lec2", name: "Lecture · reordered code (slide 17)",
      code: "# Lecture slide 17: third lw moved up (run in Mode 1 to reproduce slide 19,\n# Mode 2 to reproduce slide 21)\nlw  $t1, 0($t0)\nlw  $t2, 4($t0)\nlw  $t4, 8($t0)\nadd $t3, $t1, $t2\nsw  $t3, 12($t0)\nadd $t5, $t1, $t4\nsw  $t5, 16($t0)\n",
      regs: { 8: 64 }, mem: { 64: 10, 68: 20, 72: 30 },
    },
    {
      id: "loop", name: "Loop · array sum (BNE, flushes)",
      code: "# Sum the 4 words at addresses 0..12 and store the result at 32\naddi $t0, $zero, 0      # byte offset i\naddi $t1, $zero, 16     # end offset\naddi $s0, $zero, 0      # sum = 0\nloop:\nlw   $t2, 0($t0)        # a[i]\nadd  $s0, $s0, $t2      # sum += a[i]\naddi $t0, $t0, 4        # i++\nbne  $t0, $t1, loop\nsw   $s0, 32($zero)\n",
      regs: {}, mem: { 0: 3, 4: 8, 8: 13, 12: 21 },
    },
    {
      id: "jump", name: "Jump · J resolved in RR",
      code: "# J is resolved in RR: one wrong-path instruction is flushed\naddi $t0, $zero, 1\nj    skip\naddi $t0, $zero, 99    # never executes\nskip:\nsll  $t1, $t0, 3\nslt  $t2, $t0, $t1\n",
      regs: {}, mem: {},
    },
    {
      id: "logic", name: "Logic, shifts & compare",
      code: "# Logical, shift and comparison instructions\nori  $t0, $zero, 0xF0F0\nandi $t1, $t0, 0x00FF\nxor  $t2, $t0, $t1\nnor  $t3, $t0, $zero\nsll  $t4, $t1, 4\nsrl  $t5, $t3, 28\nsra  $t6, $t3, 28\nslti $t7, $t6, 0\nmul  $s0, $t1, $t7\n",
      regs: {}, mem: {},
    },
    {
      id: "warwaw", name: "7 · RAW vs WAR vs WAW",
      code: "# Only RAW causes stalls; WAR and WAW are detected but harmless\n# in this in-order 5-stage pipeline (registers are written only in WR)\nadd $t0, $t1, $t2     # writes $t0\nsub $t1, $t3, $t4     # WAR on $t1 (I1 reads $t1)\nor  $t0, $t5, $t6     # WAW on $t0 (I1 also writes $t0)\nand $t7, $t0, $t1     # RAW on $t0 (from I3) and $t1 (from I2)\n",
      regs: { 9: 9, 10: 6, 11: 20, 12: 5, 13: 12, 14: 3 }, mem: {},
    },
    {
      id: "swap", name: "8 · Swap two memory words",
      code: "# Swap Mem[$a0] and Mem[$a0+4]\n# sw needs the value just loaded -> load-use stall / forwarding\nlw  $t0, 0($a0)\nlw  $t1, 4($a0)\nsw  $t1, 0($a0)\nsw  $t0, 4($a0)\n",
      regs: { 4: 16 }, mem: { 16: 111, 20: 222 },
    },
    {
      id: "max", name: "9 · Max of two (SLT + BEQ + J)",
      code: "# $s2 = max($s0, $s1), then store it at address 0\nslt  $t0, $s0, $s1       # $t0 = 1 if $s0 < $s1\nbeq  $t0, $zero, first   # $s0 >= $s1 -> take $s0\nadd  $s2, $zero, $s1\nj    done\nfirst:\nadd  $s2, $zero, $s0\ndone:\nsw   $s2, 0($zero)\n",
      regs: { 16: 17, 17: 42 }, mem: {},
    },
    {
      id: "fact", name: "10 · Factorial 5! (MUL loop)",
      code: "# $v0 = 5! = 120, stored at address 0\naddi $t0, $zero, 5      # n\naddi $v0, $zero, 1      # result\nfact:\nmul  $v0, $v0, $t0\naddi $t0, $t0, -1\nbne  $t0, $zero, fact\nsw   $v0, 0($zero)\n",
      regs: {}, mem: {},
    },
    {
      id: "fib", name: "11 · Fibonacci to memory",
      code: "# Store F(0)..F(9) = 0 1 1 2 3 5 8 13 21 34 at addresses 0..36\naddi $t0, $zero, 0      # F(i-2)\naddi $t1, $zero, 1      # F(i-1)\naddi $t2, $zero, 0      # address\naddi $t3, $zero, 40     # end address\nfib:\nsw   $t0, 0($t2)\nadd  $t4, $t0, $t1\nadd  $t0, $zero, $t1\nadd  $t1, $zero, $t4\naddi $t2, $t2, 4\nbne  $t2, $t3, fib\n",
      regs: {}, mem: {},
    },
    {
      id: "scale", name: "12 · Scale array ×4 (LW → SLL → SW)",
      code: "# a[i] = a[i] << 2 for 4 words at addresses 0..12\naddi $t0, $zero, 0      # byte offset\naddi $t1, $zero, 16     # end offset\nscale:\nlw   $t2, 0($t0)        # load-use hazard with the next line\nsll  $t2, $t2, 2\nsw   $t2, 0($t0)\naddi $t0, $t0, 4\nbne  $t0, $t1, scale\n",
      regs: {}, mem: { 0: 1, 4: 2, 8: 3, 12: 4 },
    },
  ];

  // Display order, numbering and grouping of the examples in the dropdown.
  const LAYOUT = [
    ["Project examples", [["ex1"], ["ex2"], ["ex3"], ["ex4"], ["ex5"], ["ex6"]]],
    ["Lecture slides", [["lec1", "Lecture: add → sub forwarding (slides 1-7)"], ["lec2", "Lecture: reordered code (slide 17)"]]],
    ["Hazards & control flow", [["warwaw", "RAW vs WAR vs WAW"], ["swap", "Swap two memory words"], ["jump", "Jump (J resolved in RR)"], ["max", "Max of two (SLT + BEQ + J)"]]],
    ["Loops", [["loop", "Array sum loop (BNE, flushes)"], ["fact", "Factorial 5! (MUL loop)"], ["fib", "Fibonacci to memory"], ["scale", "Scale array ×4 (LW → SLL → SW)"]]],
    ["Instruction mix", [["logic", "Logic, shifts & compare"]]],
  ];
  const ORDERED = [];
  LAYOUT.forEach(([group, items]) => items.forEach(([id, title]) => {
    const ex = EXAMPLES.find((e) => e.id === id);
    const n = ORDERED.length + 1;
    ex.group = group;
    ex.name = `${n} · ${title || ex.name.replace(/^\d+\s*·\s*/, "")}`;
    ORDERED.push(ex);
  }));

  const ISA = [
    ["ADD", "add $rd, $rs, $rt", "rd ← rs + rt", "R", "arithmetic"],
    ["ADDI", "addi $rt, $rs, imm", "rt ← rs + sign-ext(imm)", "I", "arithmetic"],
    ["SUB", "sub $rd, $rs, $rt", "rd ← rs − rt", "R", "arithmetic"],
    ["MUL", "mul $rd, $rs, $rt", "rd ← low 32 bits of rs × rt", "R", "arithmetic"],
    ["AND", "and $rd, $rs, $rt", "rd ← rs & rt", "R", "logical"],
    ["ANDI", "andi $rt, $rs, imm", "rt ← rs & zero-ext(imm)", "I", "logical"],
    ["OR", "or $rd, $rs, $rt", "rd ← rs | rt", "R", "logical"],
    ["ORI", "ori $rt, $rs, imm", "rt ← rs | zero-ext(imm)", "I", "logical"],
    ["XOR", "xor $rd, $rs, $rt", "rd ← rs ^ rt", "R", "logical"],
    ["XORI", "xori $rt, $rs, imm", "rt ← rs ^ zero-ext(imm)  (extra)", "I", "logical"],
    ["NOR", "nor $rd, $rs, $rt", "rd ← ~(rs | rt)", "R", "logical"],
    ["SLL", "sll $rd, $rt, shamt", "rd ← rt << shamt", "R", "shift"],
    ["SRL", "srl $rd, $rt, shamt", "rd ← rt >>> shamt (zero fill)", "R", "shift"],
    ["SRA", "sra $rd, $rt, shamt", "rd ← rt >> shamt (sign fill)", "R", "shift"],
    ["SLT", "slt $rd, $rs, $rt", "rd ← (rs < rt) ? 1 : 0  (signed)", "R", "compare"],
    ["SLTI", "slti $rt, $rs, imm", "rt ← (rs < imm) ? 1 : 0", "I", "compare"],
    ["LW", "lw $rt, offset($rs)", "rt ← Mem[rs + offset]  (read in MA)", "I", "memory"],
    ["SW", "sw $rt, offset($rs)", "Mem[rs + offset] ← rt  (written in MA)", "I", "memory"],
    ["BEQ", "beq $rs, $rt, label", "if rs == rt: PC ← label  (resolved in EX)", "I", "control"],
    ["BNE", "bne $rs, $rt, label", "if rs != rt: PC ← label  (resolved in EX)", "I", "control"],
    ["J", "j label", "PC ← label  (resolved in RR)", "J", "control"],
    ["NOP", "nop", "no operation", "—", "nop"],
  ];

  window.MIPS_EXAMPLES = ORDERED;
  window.MIPS_ISA = ISA;
})();
