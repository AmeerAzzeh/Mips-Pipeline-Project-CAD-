# MIPS Pipeline Simulator

An interactive, cycle-accurate simulator of the classic **five-stage pipelined MIPS processor**
(**IF → RR → EX → MA → WR**), built for a university Computer Architecture project.

You write MIPS assembly, and the C++ engine really executes it, one clock cycle at a time, through
pipeline registers, a hazard detection unit, a forwarding unit and an instruction scheduler. The web
dashboard then visualises every cycle: timing diagram, datapath, registers, memory, dependencies,
forwarding paths, flushes and performance metrics.

The timing model follows the course lecture *Pipelining – Part 3* exactly. The simulator reproduces
the lecture's numbers: 23 cycles with no prevention, 13 with forwarding, and 11 with reordering + forwarding.

## Features

| Area | What you get |
|---|---|
| Assembly | 22 instructions (ADD, ADDI, SUB, MUL, AND, ANDI, OR, ORI, XOR, XORI, NOR, SLL, SRL, SRA, SLT, SLTI, LW, SW, BEQ, BNE, J, NOP), labels, `#` comments, decimal/hex immediates, all MIPS register names, line-precise error messages with suggestions |
| Pipeline | Real IF/RR/EX/MA/WR stages with IF/RR, RR/EX, EX/MA, MA/WR pipeline registers; results are written to the register file only in WR |
| Hazards | Automatic RAW/WAR/WAW analysis; RAW hazards stall correctly; load-use costs 1 stall even with forwarding |
| Forwarding | Real forwarding unit (EX/MA → EX, MA/WR → EX, newest-value priority, ForwardA/ForwardB signals); the forwarded values actually feed the ALU |
| Reordering | Dependency graph and basic blocks, then greedy list scheduling; respects RAW/WAR/WAW, memory aliasing and control flow. Every move is explained, and the final state is checked against the original order |
| Control hazards | Predict-not-taken; BEQ/BNE resolved in EX (2 flushed), J in RR (1 flushed); wrong-path instructions never commit |
| 4 execution modes | No prevention · Forwarding · Reordering · Reordering + Forwarding, all simulated in one run and compared side by side |
| Visualisation | Animated timing diagram (play/pause/step/scrub), forwarding arrows, stall/flush/bubble cells, clickable cells, per-cycle stage inspector, SVG datapath, live register file (dec/hex/bin), memory viewer, execution log, Chart.js charts |
| Metrics | Cycles, stalls, forwards, flushes, CPI, efficiency, execution time for a configurable clock, speedup |
| Speedup & Throughput | A panel under the timing diagram shows, for the selected mode, the speedup vs a non-pipelined CPU (5N / C), the speedup vs Mode 1, and the throughput in instructions per cycle and in million instructions per second, each with its formula filled in |
| Practice Quiz | Random programs at three difficulty levels: the student predicts cycles, stalls and forwards, the C++ engine checks the answer and explains every stall |
| Export | Timing diagram as a PNG image (with forwarding arrows), timeline and 4-mode comparison as CSV (opens in Excel) |
| Themes | Dark "Black & Red" theme and a light "Parchment" theme for projectors (remembered between visits); stage colours are the same in both |
| Quality | 46 C++ unit tests, including 300 random programs checked against a reference interpreter in all modes, plus 9 API tests |

## Technologies

* **C++17** simulation engine (object-oriented, no external libraries)
* **Python 3 + Flask** REST API, which calls the engine as a subprocess (JSON over stdout)
* **HTML5 / CSS3 / vanilla JavaScript** frontend, with **Chart.js** for charts
* **Docker + Gunicorn** for production deployment on **Render**

## Project structure

```
mips-pipeline-simulator/
├── cpp_engine/            C++ engine
│   ├── include/           Instruction.h RegisterFile.h Memory.h PipelineRegister.h
│   │                      HazardDetection.h ForwardingUnit.h Scheduler.h PipelineCPU.h Json.h
│   ├── src/               *.cpp + Engine.cpp (parse→reorder→simulate→JSON) + main.cpp (CLI)
│   └── CMakeLists.txt
├── backend/               app.py (Flask routes) · simulator_service.py (engine bridge)
├── frontend/              index.html · css/style.css · js/{app,pipeline,datapath,charts,examples,export,quiz}.js
├── examples/              *.asm sample programs
├── tests/                 test_*.cpp (C++ unit tests) · test_api.py (API tests)
├── build.bat  run.bat  run_tests.bat
├── Dockerfile  .dockerignore  render.yaml
├── README.md  PROJECT_EXPLANATION.md  USER_GUIDE.md  DEPLOYMENT.md
└── requirements.txt
```

## Build and run on Windows

Requirements: **Python 3.9+** in `PATH`. A C++ compiler is optional. `build.bat` uses `g++` or
`clang++` if one is installed. Otherwise it installs the portable **zig** C++ toolchain with
`pip install ziglang`, with no admin rights or system changes needed.

```bat
build.bat        :: compiles cpp_engine\build\mips_engine.exe + tests, installs Flask
run.bat          :: starts the server and opens http://127.0.0.1:5000
run_tests.bat    :: runs all C++ and API tests
```

> The very first zig build compiles zig's C++ runtime once and can take 10–20 minutes. Later builds take about 1–2 minutes.

Manual alternative with CMake + any compiler:

```bat
cmake -S cpp_engine -B cpp_engine\build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp_engine\build --config Release
pip install -r requirements.txt
python backend\app.py
```

## Run with Docker (same as production)

```bash
docker build -t mips-sim .
docker run -p 10000:10000 mips-sim     # open http://localhost:10000
```

The Docker build compiles the engine with g++ and **fails if any C++ or API test fails**.

## Deploy online

See **[DEPLOYMENT.md](DEPLOYMENT.md)** for a step-by-step guide covering GitHub, Render (free plan) and getting a public HTTPS URL.

## Example programs

The editor's *Load Example* menu has 17 programs in five groups:

| # | Group | Example | Cycles (Mode 1 / 2 / 3 / 4) |
|---|---|---|---|
| 1 | Project examples | Simple arithmetic (RAW chain) | 17 / 8 / 17 / 8 |
| 2 | | Immediate RAW dependencies | 14 / 8 / 14 / 8 |
| 3 | | Load-use hazard | 9 / 7 / 9 / 7 |
| 4 | | **Lecture: `a = b + e; c = b + f`** (seven-instruction LW/ADD/SW example) | 23 / 13 / 15 / 11 |
| 5 | | Branch instructions (BEQ taken, 2 flushed) | 13 / 10 / 13 / 10 |
| 6 | | Multiple dependencies | 17 / 8 / 17 / 8 |
| 7 | Lecture slides | add → sub forwarding (slides 1–7) | 9 / 6 / 9 / 6 |
| 8 | | Reordered code (slide 17; Mode 1 = slide 19) | 19 / 11 / 15 / 11 |
| 9 | Hazards & control flow | RAW vs WAR vs WAW | 11 / 8 / 11 / 8 |
| 10 | | Swap two memory words | 11 / 9 / 10 / 8 |
| 11 | | Jump (J resolved in RR, 1 flushed) | 13 / 9 / 13 / 9 |
| 12 | | Max of two (SLT + BEQ + J) | 14 / 10 / 14 / 10 |
| 13 | Loops | Array sum loop (BNE, flushes) | 55 / 34 / 41 / 30 |
| 14 | | Factorial 5! (MUL loop) | 48 / 30 / 48 / 30 |
| 15 | | Fibonacci to memory | 138 / 86 / 107 / 86 |
| 16 | | Scale array ×4 (LW → SLL → SW) | 70 / 36 / 70 / 36 |
| 17 | Instruction mix | Logic, shifts & compare | 27 / 13 / 21 / 13 |

All 17 examples reach identical final registers and memory in all four modes.

Each example loads suitable initial registers and memory, and you can edit both in the *Initial State* panel.

## API

| Method | Path | Body | Result |
|---|---|---|---|
| GET | `/api/health` | – | `{"status":"ok","engine":true}` |
| POST | `/api/validate` | `{code}` | errors, warnings, program, dependencies |
| POST | `/api/simulate` | `{code, registers, memory, memBytes, maxCycles, splitRegisterFile, clockPeriodNs, mode?}` | all four modes + comparison (or one mode with `mode: "1".."4"`) |

## Documentation

* [PROJECT_EXPLANATION.md](PROJECT_EXPLANATION.md): theory, design and "Possible Questions During Project Discussion"
* [USER_GUIDE.md](USER_GUIDE.md): how to use the interface
* [DEPLOYMENT.md](DEPLOYMENT.md): Render deployment guide
