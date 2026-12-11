# User Guide

## 1. Start the application

* **Locally:** double-click `run.bat` (or run `python backend\app.py`), then open <http://127.0.0.1:5000>.
* **Online:** open your Render URL (see DEPLOYMENT.md).

The badge in the top-right corner shows **C++ engine ready** when the backend works. Next to it,
**☀ Light / ☾ Dark** switches the theme (see section 13).

## 2. Screen layout

| Area | Purpose |
|---|---|
| Left: **MIPS Assembly** | Code editor with syntax highlighting, line numbers and error markers |
| Left: **Execution Settings** | Forwarding ON/OFF, Reordering ON/OFF, pipeline configuration |
| Left: **Initial State** | Initial register values and data-memory words |
| Centre: **Mode cards** | The 4 execution modes with their cycle and stall counts |
| Centre: **Cycle bar** | Reset · Prev · Play/Pause · Next · Last, cycle slider, speed |
| Centre: **Tabs** | Pipeline Diagram, Processor Datapath, Data Dependencies, Forwarding Unit, Reordering, Performance, Control Hazards, Execution Log, Practice Quiz, ISA Reference |
| Centre: **Speedup & Throughput** | Under the timing diagram (Pipeline Diagram tab): speedup and throughput of the selected mode |
| Right | Register file (DEC/HEX/BIN) and data memory, both showing the **selected cycle** |

## 3. Writing MIPS instructions

```asm
# comment
start:                    # label on its own line
    addi $t0, $zero, 0x10 # hex or decimal immediates
    lw   $t1, 4($t0)      # offset(base)
loop: add $t2, $t2, $t1   # label before an instruction
    bne  $t2, $zero, loop
    j    end
end:
```

* Registers: `$zero $at $v0-$v1 $a0-$a3 $t0-$t9 $s0-$s7 $k0-$k1 $gp $sp $fp $ra` or `$0`–`$31`.
* Click **Validate** to check the syntax. Errors appear under the editor with their line number, and the
  line is highlighted in red. Unknown mnemonics get a suggestion ("Did you mean 'add'?").
* The **ISA Reference** tab lists every instruction with its syntax and operation.
* Use **Load Example** to load a sample program with suitable initial registers and memory. The 17 examples are
  grouped: *Project examples* (1–6), *Lecture slides* (7–8), *Hazards & control flow* (9–12), *Loops* (13–16)
  and *Instruction mix* (17). **Clear Code** empties the editor.
* Press **Run Simulation** (or **Ctrl+Enter**). All four modes are simulated at once.

## 4. Initial registers and memory

In *Initial State*, type values in decimal or hex for any register. For memory, add rows of
*byte address → value* (addresses must be multiples of 4). Any change marks the run as outdated;
press **Run Simulation** again. **Zero all** clears everything.

## 5. Changing execution modes

Click one of the mode cards, or use the switches. *Forwarding* + *Reordering* map to:

| Mode | Forwarding | Reordering |
|---|---|---|
| 1 No Hazard Prevention | off | off |
| 2 Forwarding | on | off |
| 3 Reordering | off | on |
| 4 Reordering + Forwarding | on | on |

Switching modes is instant because all modes were already simulated. Under *Pipeline configuration*
you can also enable the split-cycle register file (textbook variant), and set the clock period used
for execution time, the memory size and the cycle limit. Changing these re-runs the simulation automatically.

## 6. Executing cycle by cycle

* **Next ▶ / ◀ Prev** (or the → / ← keys) step one clock cycle. **Play** (Space) animates, and
  **Speed** controls how fast. **⏮ Reset** (Home) returns to cycle 0, and **⏭** (End) jumps to the end.
* Drag the slider or click a **C<n>** column header to jump to any cycle.
* With *animate up to selected cycle* on, future cells are faded, so you see instructions move
  through the pipeline.
* Below the diagram, the **stage inspector** shows what IF, RR, EX, MA and WR do in the selected cycle.
  This includes the registers read, the ALU inputs and result, memory operations, forwarding, stall
  decisions and register writes. **Cycle N — what happens** lists every event of that cycle.
* **Click any cell** in the diagram for details about that instruction in that cycle.

### Reading the timing diagram

| Cell | Meaning |
|---|---|
| IF RR EX MA WR | stage occupied in that cycle |
| **STALL** (red stripes) | the instruction waits in RR. A bubble enters EX |
| **–** (dashed) | fetch delayed because the previous instruction is stalled (as in the slides) |
| **FLUSH** | wrong-path instruction removed after a taken branch or jump |
| turquoise arrow | forwarding, labelled with the register: it starts at the cell where the value is **produced** (EX for ALU instructions, MA for `lw`) and ends at the consumer's EX. The path name (EX/MA → EX or MA/WR → EX) only says which pipeline register holds the value when it is forwarded |
| coloured registers | the same colour marks a producer's destination and the consumer's source of a RAW hazard |

## 7. Inspecting dependencies

Open **Data Dependencies**. The summary cards count RAW dependencies, RAW hazards, load-use cases, WAR
and WAW. The table lists each dependency with producer, consumer, register, distance, whether it is a
hazard, and the stalls without and with forwarding. It also shows the stage/forwarding path and the
stalls **observed** in the selected mode. Use the RAW/WAR/WAW check boxes to filter, and hover a row for an explanation.

## 8. Forwarding, reordering, performance, control hazards

* **Forwarding Unit:** the unit's logic, counts per path, and every forwarding event (click a row to jump to that cycle).
  In modes without forwarding it shows, for comparison, what forwarding would do.
* **Reordering:** choose *A (without forwarding)* or *B (with forwarding)*. You see the original and
  reordered code side by side (moved lines are highlighted), why each instruction moved, the hazards
  eliminated and remaining, the cycles saved, a ✔ confirming identical final state, and the dependency graph.
* **Performance:** a metric table for all modes (cycles, stalls, forwards, flushes, CPI, efficiency,
  time, speedup), the formulas, charts, and four mini timing diagrams side by side.
* **Control Hazards:** the branch policy and every branch, jump and flush event.
* **Processor Datapath:** the components and wires used by each stage in the selected cycle. Forwarding wires
  animate in turquoise, and stalled latches turn red.
* **Execution Log:** a cycle-by-cycle text log with filters. Click a cycle to select it.

## 9. Reproducing the lecture examples

| Lecture | Example to load | Mode | Expected |
|---|---|---|---|
| Slides 1–2 (add → sub, no forwarding) | 7 · Lecture: add → sub | 1 | 9 cycles, 3 stalls |
| Slides 5–7 (forwarding) | 7 · Lecture: add → sub | 2 | 6 cycles, EX/MA → EX arrow |
| Slides 9–10 (load-use) | 3 · Load-Use Hazard | 2 | 1 stall + MA/WR → EX |
| Slide 13 (no prevention) | 4 · Lecture a=b+e; c=b+f | 1 | 23 cycles |
| Slide 15 (forwarding) | 4 · Lecture | 2 | 13 cycles |
| Slide 17/21 (reorder + forwarding) | 4 · Lecture | 4 | 11 cycles (2 fewer) |
| Slide 19 (reordered code, no forwarding) | 8 · Lecture: reordered code | 1 | 19 cycles |

## 10. Speedup & Throughput panel

Under the timing diagram, four cards describe the **selected mode** (switching modes updates them):

| Card | Formula | Meaning |
|---|---|---|
| Speedup vs non-pipelined | (5 × N × T) / (C × T) = 5N / C | how much faster than a CPU that needs 5 cycles per instruction. The card also shows the ideal value for this program, 5N / (N + 4), and the limit of 5× |
| Speedup vs Mode 1 | C<sub>Mode 1</sub> / C | gain of forwarding / reordering over stalls only, and how many cycles were saved |
| Throughput (per cycle) | N / C | instructions completed per clock cycle (ideal pipeline 1, non-pipelined 0.2) |
| Throughput (per time) | N / (C × T) | in million instructions per second, using the clock period T |

N = committed instructions, C = total cycles, T = clock period. Change T under *Pipeline configuration*.

## 11. Exporting results

Above the timing diagram, **Export** offers:

* **🖼 Diagram PNG**: an image of the timing diagram of the selected mode, with forwarding arrows (if
  enabled), a legend and a title with cycles, stalls, forwards, CPI and speedup. It uses the current theme.
* **Timeline CSV**: the stage of every instruction in every cycle.
* **Comparison CSV**: the four modes with cycles, stalls, forwards, flushes, CPI, efficiency, time,
  both speedups and throughput.

The files are saved to your browser's download folder and open directly in Excel.

## 12. Practice Quiz

The **Practice Quiz** tab generates a random short program and an execution mode:

1. Choose **Easy** (ALU only, Modes 1–2), **Medium** (with `lw`, also asks for the number of forwards) or
   **Hard** (with `lw`/`sw`, all four modes including reordering).
2. Enter your prediction of the **total clock cycles** and **stall cycles** (and forwarded operands), using
   Latin or Arabic digits.
3. Press **✔ Check answer**. The C++ engine simulates the program and shows the correct values, the
   formula Cycles = (N + 4) + stalls, each stall (which instruction waits for which register and why),
   the forwarding paths used and a mini timing diagram. **Show answer** reveals it without scoring.
4. **Open in simulator** loads the same program into the editor and runs it, so you can step through it.

*Hints* lists the rules used by the simulator, and the score is kept while the page is open.

## 13. Themes

**☀ Light** switches to a light theme, which is easier to read on a projector, and **☾ Dark** switches back
to the default black & red theme. The choice is remembered by the browser. Stage colours (IF, RR, EX, MA,
WR), stalls and forwarding arrows look the same in both themes.

