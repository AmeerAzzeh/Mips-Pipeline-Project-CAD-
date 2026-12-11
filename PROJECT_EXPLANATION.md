# Project Explanation: Five-Stage MIPS Pipeline Simulator

This document explains the theory behind the project, the design decisions, and how they map to the
lecture *Pipelining – Part 3* (the primary reference). Where the simulator goes beyond the slides,
for example branches, the section is marked **[standard MIPS assumption]**.

---

## 1. Project overview

The project is an educational simulator of the classic in-order five-stage MIPS pipeline. A student
writes MIPS assembly. A **C++17 engine** parses it, optionally reorders it, and executes it cycle by
cycle through real pipeline registers. A **Flask** API returns the complete event trace as JSON, and
a **vanilla-JavaScript** dashboard visualises it. All four hazard-handling strategies are simulated
on every run, so their timing can be compared directly while their final architectural state stays
identical.

## 2. Why pipelining is used

A non-pipelined processor finishes one instruction before starting the next. With five steps per
instruction, N instructions take about 5N cycles. Pipelining overlaps the steps like an assembly line:
while one instruction executes, the next one reads registers and the one after that is being fetched.
In the ideal case one instruction completes every cycle, so N instructions take **N + 4** cycles
(4 cycles to fill the pipeline). The ideal speedup approaches the number of stages (5×). Hazards
prevent the ideal case: they force the pipeline to wait (stall) or discard work (flush).

## 3. The five pipeline stages (lecture terminology)

| Stage | Name | What the simulator does |
|---|---|---|
| **IF** | Instruction Fetch | Reads the instruction at PC from instruction memory and sets PC ← PC + 4 |
| **RR** | Register Read (decode) | Decodes the instruction, reads source registers, runs the hazard detection unit, and resolves `j` |
| **EX** | Execute | The ALU performs the operation, computes the address for lw/sw and compares for beq/bne. The forwarding muxes select the operands |
| **MA** | Memory Access | `lw` reads data memory and `sw` writes it. Other instructions pass their ALU result through |
| **WR** | Write Result | The result is written into the register file. This is the only place registers change |

## 4. Pipeline registers

The pipeline registers between the stages are modelled as C++ structs (`PipelineRegister.h`):

| Register | Textbook name | Contents |
|---|---|---|
| IF/RR | IF/ID | instruction id, PC |
| RR/EX | ID/EX | instruction, values read in RR (rs, rt), bubble flag |
| EX/MA | EX/MEM | ALU result, store data, destination register, isLoad/isStore |
| MA/WR | MEM/WB | value to write (ALU result or loaded word), destination register |

Each cycle the engine computes every stage from the *current* register contents and builds the *next*
contents, then commits them all at once. This is how the clock edge works in hardware.

## 5. Data dependencies

Two instructions are **dependent** when they use the same register (or memory location) and their
order matters. A dependency is a property of the **program**. A **hazard** appears only when the
**pipeline timing** could make an instruction use a wrong value. Every hazard comes from a dependency,
but not every dependency causes a hazard: for example, a RAW dependency between instructions that are
5 apart causes no stall.

## 6. RAW, WAR and WAW

* **RAW (Read After Write, true dependency):** `add $s0,…` then `sub $t2,$s0,…`. The consumer needs the
  producer's result. In this pipeline operands are read in RR (stage 2) but results are written in
  WR (stage 5), so **RAW is the hazard that needs handling**.
* **WAR (Write After Read, anti-dependency):** I1 reads `$t1`, and a later I2 writes `$t1`. In an in-order
  five-stage pipeline I1 always reads (RR) long before I2 writes (WR), so **WAR is never a hazard here**.
* **WAW (Write After Write, output dependency):** both write the same register. All writes happen in WR in
  program order, so **WAW is never a hazard here**.

WAR and WAW still matter for **reordering**: swapping such instructions would change the result. The
*Data Dependencies* panel lists all three types. For each one it shows the producer, the consumer,
the register, the distance, whether it is a pipeline hazard, the stalls with and without forwarding,
the stages and forwarding path involved, and the stalls actually observed in the simulation.

## 7. Pipeline stalls (Mode 1, lecture slides 1–2 and 12–13)

Without forwarding, the consumer must read the register **after** the producer has written it. The
lecture's diagrams show the consumer's RR **one cycle after** the producer's WR. For example,
add/sub needs 3 stalls (9 cycles in total):

```
            C1  C2  C3  C4  C5  C6  C7  C8  C9
add $s0     IF  RR  EX  MA  WR
sub ,$s0        IF  -   -   -   RR  EX  MA  WR
```

The **hazard detection unit** in RR compares the consumer's source registers with the destination
registers of the instructions currently in EX, MA and WR. On a match it:

1. holds PC and the IF/RR register (no new fetch: PCWrite = 0, IF/RR.Write = 0),
2. inserts a **bubble** (NOP) into RR/EX, and
3. retries the next cycle.

Stalls needed for a RAW at distance *d* (adjacent means *d* = 1): **max(0, 4 − d)**.

The seven-instruction lecture example needs 4 × 3 = 12 stall cycles and **23 cycles**, exactly as on
slide 13. The simulator also offers a *split-cycle register file* option (write in the first half of a
cycle, read in the second, as in the textbook). It saves one stall per hazard. It is clearly marked as
not being the lecture model.

## 8. Forwarding and bypassing (Mode 2, slides 3–8, 14–15, 22–23)

"*As soon as the ALU creates the sum for the add, we can supply it as an input for the subtract.*"
The forwarding unit compares the EX instruction's source registers with the destinations held in
EX/MA and MA/WR and drives the ALU input multiplexers:

```
if EX/MA.RegWrite and EX/MA.Rd ≠ 0 and EX/MA.Rd = RR/EX.Rs and not EX/MA.isLoad → ForwardA = 10 (EX/MA → EX)
else if MA/WR.RegWrite and MA/WR.Rd ≠ 0 and MA/WR.Rd = RR/EX.Rs              → ForwardA = 01 (MA/WR → EX)
else                                                                          → ForwardA = 00 (register file)
```

The same logic with Rt drives ForwardB. It also covers `sw` store data and `beq`/`bne` operands.
Checking EX/MA first gives **priority to the newest value** when two in-flight instructions write the
same register.

The forwarded value **really replaces** the ALU operand in the engine (`PipelineCPU.cpp`). The tests
check the resulting register values, not just the timing.

Because the register file in the lecture model is not split-cycle, a producer exactly three
instructions ahead would be in WR while the consumer reads in RR. The simulator handles this with a
**WR → RR register-file bypass**, which is also counted and drawn as a forwarding operation.

"*Forwarding paths are valid only if the destination stage is later in time than the source stage.*"
This is why a loaded value (available only at the end of MA) cannot reach the EX stage of the next
instruction in the same cycle.

## 9. Load-use hazards (slides 8–10)

```
lw  $t0, 0($t1)      IF  RR  EX  MA  WR
add $t2, $t0, $t3        IF  -   RR  EX  MA  WR        ← 1 stall, then MA/WR → EX
```

Even with forwarding, the hazard detection unit stalls one cycle when the instruction in EX is a load
whose destination is a source of the instruction in RR. In the next cycle the load is in WR and its
data is forwarded MA/WR → EX. The lecture's seven-instruction example with forwarding therefore has
2 stalls and takes **13 cycles** (slide 15).

## 10. Instruction reordering (slides 11–21)

The scheduler (`Scheduler.cpp`) works in five steps:

1. **Splits the program into basic blocks.** A label starts a block, and a branch or jump ends one.
   Instructions never move across block boundaries, and the branch stays last in its block, which
   preserves control dependencies.
2. **Builds a dependency graph inside each block.** An edge i → j is added for RAW, WAR or WAW on a
   register, and for **memory**: two memory operations involving a store keep their order unless they
   provably access different words, meaning the same base register, unchanged between them, with
   offsets that differ by ≥ 4. Otherwise aliasing cannot be ruled out, and the order is kept.
3. **Greedy list scheduling.** Among the *ready* instructions (all predecessors already scheduled), it
   picks the one that would cause the fewest stalls in the current mode, using an analytic timing
   model that matches the simulator cycle for cycle (verified by a test on 200 random programs).
   Ties keep the original order. A second tie-break (critical-path height) is also tried, and the
   better result is kept.
4. **Keeps the original order** if the result is not strictly faster, and explains why
   (dependency chain, possible aliasing, or block boundaries).
5. **Verifies correctness.** The original and reordered programs are both simulated, and their final
   registers and memory are compared. The panel shows ✔ when they match.

For the lecture example with forwarding, the scheduler finds exactly the slide-17 order (the third
`lw` moves up to position 3). That removes both load-use stalls: **11 cycles**, which is 2 fewer than
forwarding alone, as stated on slide 17. Without forwarding (Mode 3) the scheduler optimises for the
no-forwarding timing and finds an order with 15 cycles. Slide 19 instead runs the slide-17 order
without forwarding, which takes 19 cycles. You can reproduce slide 19 exactly by loading the
*8 · Lecture: reordered code* example in Mode 1.

The panel shows the original and reordered sequences, an explanation of every moved instruction, the
hazards eliminated, the remaining hazards and the cycles saved. Not every program can be improved.
For example, a pure dependency chain cannot be, and the simulator says so instead of claiming a gain.

## 11. Control hazards [standard MIPS assumption]

The slides do not cover branches, so the simulator uses a common, clearly documented policy:

* **Predict not taken:** fetching continues at PC + 4.
* **BEQ/BNE are resolved in EX** (operands may be forwarded). When the branch is taken, the
  instructions in RR and IF are **flushed** (turned into bubbles) and PC ← target, a 2-cycle penalty.
  When it is not taken there is no penalty.
* **J is resolved in RR:** the single instruction fetched behind it is flushed, a 1-cycle penalty.
* Flushed instructions never reach MA or WR, so **wrong-path instructions can never change registers or
  memory**. Tests check this, including a wrong-path `sw`.
* A cycle limit (default 2000) stops infinite loops with a clear message.

## 12. Register file and memory

* 32 × 32-bit registers with standard names. `$zero` is hard-wired: writes are ignored, and a warning is shown.
* Separate instruction memory (the parsed program, PC = 4 × index) and data memory (byte-addressed,
  word-aligned, configurable size from 256 B to 16 KB). Misaligned or out-of-range accesses stop the
  simulation with a precise error ("Cycle 5, I2 'lw …': Unaligned word access at address 2").
* The register table shows the state at the **end of the selected cycle**. Registers written in WR
  are pink, registers read in RR are cyan, and values that differ from the initial state are yellow.
  The memory viewer highlights the store or load of the selected cycle.

## 13. Simulator architecture

```
 Browser (HTML/CSS/JS)  ──HTTP JSON──►  Flask (backend/app.py)
                                          │  simulator_service.py builds a text request
                                          ▼
                                 mips_engine (C++ CLI)  ── stdin: CONFIG/REG/MEM/CODE
                                          │               stdout: one JSON document
   Parser → Scheduler (optional) → PipelineCPU (HazardDetectionUnit + ForwardingUnit
                                     + RegisterFile + Memory + pipeline registers)
```

C++ modules: `Instruction` (ISA + parser), `RegisterFile`, `Memory`, `PipelineRegister`,
`HazardDetection` (runtime stall unit + static dependency analysis), `ForwardingUnit`, `Scheduler`,
`PipelineCPU` (the cycle loop), `Engine` (parse → reorder → simulate → JSON), and `main` (CLI).

## 14. How the C++ engine communicates with Python

The engine is a small command-line program, so no Python/C++ binding layer is needed and the same
binary works on Windows and Linux. For every request, Python runs
`mips_engine simulate` with `subprocess.run`, writes a plain-text request to stdin:

```
CONFIG forwarding=1 reorder=0 split=0 mem=1024 maxcycles=2000
REG 8 64
MEM 64 10
CODE
lw $t1, 0($t0)
...
```

It then parses the JSON the engine prints. `/api/simulate` runs the four modes (four processes, a few
milliseconds each) and computes the comparison metrics. The engine is stateless, so nothing has to
persist on the server.

## 15. How the frontend visualises simulation events

The JSON contains:

* `timeline`: one row per *dynamic* instruction (loops create several rows) with its stage per cycle
  (IF/RR/EX/MA/WR/STALL/FLUSH);
* `cycles[]`: for every cycle, the occupant and description of each stage, register reads, ALU inputs
  and output, the memory access, forwarding signals, events (stall, forward, flush, regwrite…), and a
  full register snapshot;
* `forwardEvents`, `stallEvents`, `flushEvents`, `memWrites`, `dependencies`, `reorder`, `stats`.

`pipeline.js` draws the timing diagram from `timeline`. It draws forwarding arrows from
`forwardEvents`, starting each arrow where the value is produced (the producer's EX, or MA for a
`lw`) and ending at the consumer's EX, adds "–" cells where a fetch was delayed (as in the
slides), and colours dependent registers with matching colours. `datapath.js` lights up the SVG
datapath from the stage occupancy of the selected cycle. The register and memory views are rebuilt
from the snapshot of the selected cycle. Nothing in the diagrams is hard-coded.

`export.js` redraws the same data on a canvas to save it as a PNG, and writes the timeline and the
mode comparison as CSV. `quiz.js` generates random programs for the Practice Quiz and checks the
student's prediction against the engine's result for the same program.

## 16. Performance metrics

With N = committed instructions (flushed instructions are excluded) and C = total cycles until the
last WR:

| Metric | Formula |
|---|---|
| Ideal cycles | N + 4 |
| CPI | C / N |
| Pipeline efficiency | (N + 4) / C × 100 % |
| Execution time | C × clock period |
| Speedup vs Mode 1 | C<sub>Mode 1</sub> / C<sub>mode</sub> |
| Speedup vs non-pipelined | (5 × N × T) / (C × T) = 5N / C |
| Ideal speedup for this program | 5N / (N + 4), which approaches 5 (the number of stages) as N grows |
| Throughput (per cycle) | N / C instructions per cycle (ideal 1, non-pipelined 0.2) |
| Throughput (per time) | N / (C × T), shown in million instructions per second |
| Stalls | cycles in which the hazard detection unit held an instruction in RR |
| Forwards | operand values delivered by a bypass path |

Lecture example (7 instructions): 23 / 13 / 15 / 11 cycles, so the CPI is 3.29 / 1.86 / 2.14 / 1.57,
and the speedup over Mode 1 is 1 / 1.77 / 1.53 / 2.09.

The **Speedup & Throughput** panel under the timing diagram shows these values for the selected mode
with the numbers substituted into each formula. For the lecture example in Mode 2 (N = 7, C = 13,
T = 1 ns): speedup vs non-pipelined = 35 / 13 = 2.69×, speedup vs Mode 1 = 23 / 13 = 1.77×,
throughput = 7 / 13 = 0.538 instructions per cycle = 538.5 million instructions per second.

Every simulation satisfies **C = (N + 4) + stalls + flushed instructions**. The Practice Quiz relies on
this, and it was checked on 180 random programs in all modes.

## 17. Testing methodology

* **46 C++ unit tests** (`tests/*.cpp`, own mini framework, about 3,100 checks):
  - every instruction type, wrap-around arithmetic, zero/sign extension, shifts, `$zero` protection, and parser errors;
  - the lecture timings, checked row by row (`. . IF STALL STALL STALL RR EX MA WR` …): 9, 23, 13, 11 and 19 cycles;
  - forwarding paths, signals, newest-value priority, delivered values, and the load-use stall;
  - LW/SW, the MA-stage store, alignment and bounds errors, and memory size;
  - scheduler: lecture order, aliasing rules, block boundaries, and "no reordering possible";
  - branches and jumps: flush counts, the wrong path never committing, loops, and the cycle limit;
  - **randomised verification:** 300 random programs (with and without branches) are executed by a
    simple non-pipelined reference interpreter (the golden model) and by the pipeline in all
    8 combinations of forwarding/reordering/split-cycle. Registers and memory must match exactly;
  - the analytic timing model must equal the simulator on 200 random programs;
  - reordering must never increase the cycle count.
* **9 API tests** (`tests/test_api.py`): the lecture's four modes, the metric formulas, validation
  errors, malformed requests, runtime errors and the loop guard.
* The Docker build runs both suites. A failing test fails the deployment.

## 18. Known limitations and architectural assumptions

* Subset ISA (22 instructions): no HI/LO, `mult`/`div`, byte or half-word loads, `jal`/`jr`, syscalls, or exceptions.
  `add`/`addi` wrap around instead of trapping on overflow. `mul` keeps the low 32 bits.
* Lecture model: no split-cycle register file (optional switch), and no fetch while RR is stalled.
* Static branch policy only (predict-not-taken, no delay slot, no dynamic predictor).
  The dependency analysis is straight-line (program order) and ignores control flow.
* The scheduler is greedy (not optimal in general) and works only inside basic blocks. Its memory
  disambiguation is conservative: it only reasons about the same base register with constant offsets.
* Single-cycle memory (no caches or misses). One instruction is issued per cycle.

---

## Possible Questions During Project Discussion

**1. Why are there exactly 3 stalls between `add $s0,…` and `sub …,$s0,…` without forwarding?**
`add` writes `$s0` in WR (cycle 5). In the lecture model, `sub` may read registers only after that
write, in cycle 6. Normally it would read in cycle 3, so it waits during cycles 3, 4 and 5: 3 stalls.

**2. What is the difference between a dependency and a hazard?**
A dependency is a relationship in the program. A hazard is a timing problem in a specific pipeline
that would produce a wrong result if nothing were done. Every hazard comes from a dependency, but a
far-apart dependency causes no hazard.

**3. Why are WAR and WAW not hazards in this pipeline?**
Instructions move in order, every instruction reads in stage 2 and writes in stage 5, and writes
happen in program order. A later write can therefore never overtake an earlier read or write.

**4. Then why does the simulator still detect them?**
Because the scheduler must not swap such instructions. Reordering a WAR or WAW pair would change the
final result.

**5. How does forwarding work in hardware?**
Multiplexers in front of the ALU inputs choose between the value read in RR, the ALU result held in
EX/MA, and the write-back value in MA/WR. The forwarding unit compares register numbers to set
ForwardA and ForwardB.

**6. Why does EX/MA have priority over MA/WR?**
If both hold a write to the same register, EX/MA contains the younger instruction, so its value is
the most recent one in program order.

**7. Why can't forwarding remove the load-use stall?**
A load's data exists only at the end of MA. The next instruction needs it at the start of its EX,
which is the same clock edge. That would mean going backwards in time, so one bubble is unavoidable.

**8. What does the hazard detection unit do during a stall?**
It disables writing PC and IF/RR (the instructions in IF and RR stay where they are) and zeroes the
control signals going into RR/EX, which creates a bubble.

**9. What is a bubble?**
A NOP that moves through EX, MA and WR without doing anything. It is created by a stall or a flush.

**10. How did you reproduce the lecture's 23-cycle result?**
With a cycle-accurate simulation using the rule "RR after the producer's WR" and no fetch while RR
stalls. A unit test checks the full 23-cycle table row by row.

**11. Why does reordering + forwarding save exactly 2 cycles in the lecture example?**
Moving the third `lw` up puts an independent instruction between each `lw` and its `add`. Both
load-use stalls disappear: 13 → 11 cycles, which is the ideal N + 4.

**12. How does the scheduler know an instruction may be moved?**
It builds a dependency graph (RAW/WAR/WAW, memory and control edges) inside each basic block. An
instruction may be scheduled only after all its predecessors in that graph.

**13. When are two memory instructions considered independent?**
When both are loads, or when they use the same base register, that register is not modified between
them, and the offsets differ by at least 4 bytes. Otherwise they might alias, so their order is kept.

**14. Why don't you move instructions across labels or branches?**
A label can be reached from elsewhere, and a branch decides which instructions execute. Moving code
across them could change which instructions run. These are control dependencies.

**15. How do you prove reordering doesn't change the program?**
In two ways. Every run simulates both orders and compares the final registers and memory. The tests
also run 300 random programs in all modes against a reference interpreter.

**16. What is your branch policy and its cost?**
Predict not taken, with branches resolved in EX. A taken branch flushes 2 instructions (2-cycle
penalty) and a not-taken branch costs nothing. `j` is resolved in RR and costs 1 cycle.

**17. How do you guarantee wrong-path instructions don't change state?**
They are squashed while they are in IF or RR. State only changes in MA (memory) and WR (registers),
which flushed instructions never reach.

**18. How is CPI computed, and why is it above 1 even with no stalls?**
CPI = cycles / instructions, including the 4 fill cycles. With no stalls CPI = (N + 4)/N, which tends
to 1 for long programs.

**19. Why use a subprocess instead of a Python C++ extension?**
It is simpler, portable (the same binary runs on Windows and Linux), isolates crashes and timeouts,
and the JSON interface is easy to test independently.

**20. Is the diagram generated or drawn by hand?**
It is generated. Every cell comes from the engine's per-cycle event trace, so changing the code or
the mode changes the diagram.

**21. What is the register-file bypass (WR → RR)?**
When the producer is in WR while the consumer is in RR, the value is written that cycle. In the
lecture model the register file doesn't do write-then-read in one cycle, so a bypass passes the
value straight to RR. With a split-cycle register file this happens naturally.

**22. What does the split-cycle option change?**
The register file writes in the first half of the cycle and reads in the second, so RR can happen in
the same cycle as WR. Adjacent RAW then needs 2 stalls instead of 3 (the H&P textbook model).

**23. Why can forwarding not help a branch that depends on a load immediately before it?**
The branch compares its operands in EX, so it behaves like any EX consumer: a load right before it
causes one load-use stall, and an ALU result is forwarded with no stall.

**24. What happens with an infinite loop?**
The engine stops at the configurable cycle limit and reports it. The diagram still shows the
executed cycles.

**25. What would you add next?**
A branch predictor (1- or 2-bit), `jal`/`jr`, exceptions, a cache model, and an optimal scheduler for
small blocks.

**26. Why can the speedup of a 5-stage pipeline never exceed 5?**
A non-pipelined CPU needs 5 cycles per instruction (5N), and a pipeline needs at least N + 4 cycles.
The speedup 5N / (N + 4) is always below 5 and only approaches 5 for very long programs with no
stalls or flushes. Hazards make C larger, so the real speedup is lower (2.69× in the lecture example
with forwarding).

**27. What is the difference between throughput and latency?**
Latency is the time one instruction needs from IF to WR: still 5 cycles, pipelining does not make it
shorter. Throughput is how many instructions finish per cycle (N / C). Pipelining improves throughput,
ideally to 1 instruction per cycle, by overlapping instructions.

**28. What exactly is a flush good for, and what does it cost?**
With predict-not-taken, the instructions after a branch are fetched before the branch is resolved.
If the branch is taken, those instructions are on the wrong path. The flush turns them into bubbles
before they reach MA or WR, so they never change memory or registers (correctness). The cost is the
lost cycles: Cycles = (N + 4) + stalls + flushes (Example 5: 8 + 2 = 10 cycles in Mode 2).

**29. Why does a taken BNE in the loop examples flush only 1 instruction instead of 2?**
A taken BEQ/BNE flushes the instructions that were really fetched after it. In Example 13 only one
`sw` follows the `bne`, and nothing is fetched past the end of the program, so one instruction is
flushed per taken branch. In Examples 15 and 16 the `bne` is the last instruction, so it flushes nothing.

**30. The path says "MA/WR → EX", so is the value read from memory?**
No. MA/WR is the pipeline register between MA and WR. For an ALU instruction it simply still holds
the ALU result two cycles after EX. That is why the arrow starts at the producer's EX. Only for a `lw`
does the value come from data memory, and then the arrow starts at MA.
