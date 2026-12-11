"""Bridge between Flask and the compiled C++ simulation engine.

The engine is a command-line program that reads a plain-text request on stdin
and prints one JSON document on stdout. This module builds that request,
runs the engine as a subprocess and returns the parsed result.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
_EXE = "mips_engine.exe" if os.name == "nt" else "mips_engine"

MAX_SOURCE_CHARS = 40_000
REG_COUNT = 32

MODES = {
    "1": {"name": "No Hazard Prevention", "forwarding": False, "reorder": False},
    "2": {"name": "Forwarding", "forwarding": True, "reorder": False},
    "3": {"name": "Reordering", "forwarding": False, "reorder": True},
    "4": {"name": "Reordering + Forwarding", "forwarding": True, "reorder": True},
}


class EngineError(RuntimeError):
    """Raised when the engine binary is missing or fails."""


def engine_path() -> Path:
    env = os.environ.get("MIPS_ENGINE_PATH")
    if env:
        return Path(env)
    return ROOT / "cpp_engine" / "build" / _EXE


def engine_available() -> bool:
    return engine_path().is_file()


def _to_int(value, default=0) -> int:
    if isinstance(value, bool):
        return int(value)
    if isinstance(value, int):
        return value
    try:
        return int(str(value).strip(), 0)
    except (TypeError, ValueError):
        return default


def _wrap32(v: int) -> int:
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v


def normalise_options(payload: dict) -> dict:
    mem = _to_int(payload.get("memBytes", 1024), 1024)
    mem = max(64, min(65536, mem - mem % 4))
    max_cycles = max(10, min(20000, _to_int(payload.get("maxCycles", 2000), 2000)))
    regs = {}
    for k, v in (payload.get("registers") or {}).items():
        idx = _to_int(k, -1)
        if 0 < idx < REG_COUNT:
            regs[idx] = _wrap32(_to_int(v))
    memory = {}
    for k, v in (payload.get("memory") or {}).items():
        addr = _to_int(k, -1)
        if 0 <= addr < mem and addr % 4 == 0:
            memory[addr] = _wrap32(_to_int(v))
    return {
        "split": bool(payload.get("splitRegisterFile", False)),
        "memBytes": mem,
        "maxCycles": max_cycles,
        "registers": regs,
        "memory": memory,
    }


def build_request(source: str, forwarding: bool, reorder: bool, opts: dict) -> str:
    lines = [
        "CONFIG forwarding={} reorder={} split={} mem={} maxcycles={}".format(
            int(forwarding), int(reorder), int(opts["split"]), opts["memBytes"], opts["maxCycles"]
        )
    ]
    lines += [f"REG {r} {v}" for r, v in sorted(opts["registers"].items())]
    lines += [f"MEM {a} {v}" for a, v in sorted(opts["memory"].items())]
    lines.append("CODE")
    return "\n".join(lines) + "\n" + source.replace("\r\n", "\n")


def call_engine(command: str, request: str, timeout: float = 20.0) -> dict:
    exe = engine_path()
    if not exe.is_file():
        raise EngineError(
            f"Simulation engine not found at {exe}. Run build.bat (Windows) or build the Docker image first."
        )
    try:
        proc = subprocess.run(
            [str(exe), command],
            input=request.encode("utf-8"),
            capture_output=True,
            timeout=timeout,
            check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise EngineError("The simulation engine timed out.") from exc
    if proc.returncode != 0:
        raise EngineError(f"Engine exited with code {proc.returncode}: {proc.stderr.decode(errors='replace')[:500]}")
    try:
        return json.loads(proc.stdout.decode("utf-8"))
    except json.JSONDecodeError as exc:
        raise EngineError("The engine returned invalid JSON.") from exc


def check_source(source) -> str:
    if not isinstance(source, str):
        raise ValueError("'code' must be a string.")
    if len(source) > MAX_SOURCE_CHARS:
        raise ValueError(f"Program is too long (max {MAX_SOURCE_CHARS} characters).")
    return source


def validate(source: str, payload: dict) -> dict:
    opts = normalise_options(payload)
    return call_engine("validate", build_request(check_source(source), False, False, opts))


def simulate_mode(source: str, mode: str, payload: dict) -> dict:
    opts = normalise_options(payload)
    m = MODES[mode]
    result = call_engine("simulate", build_request(check_source(source), m["forwarding"], m["reorder"], opts))
    result["mode"] = {"id": mode, **m}
    return result


def simulate_all(source: str, payload: dict) -> dict:
    """Run all four execution modes and compute comparison metrics."""
    opts = normalise_options(payload)
    source = check_source(source)
    clock_ns = float(payload.get("clockPeriodNs", 1.0) or 1.0)
    clock_ns = max(0.001, min(1e6, clock_ns))
    results = {}
    for mode_id, m in MODES.items():
        res = call_engine("simulate", build_request(source, m["forwarding"], m["reorder"], opts))
        if not res.get("ok"):
            return {"ok": False, "errors": res.get("errors", []), "warnings": res.get("warnings", [])}
        res["mode"] = {"id": mode_id, **m}
        results[mode_id] = res
    base_cycles = results["1"]["stats"]["cycles"] or 1
    comparison = []
    for mode_id, res in results.items():
        st = res["stats"]
        n = st["instructions"]
        cycles = st["cycles"]
        comparison.append(
            {
                "mode": mode_id,
                "name": MODES[mode_id]["name"],
                "cycles": cycles,
                "instructions": n,
                "stalls": st["stalls"],
                "forwards": st["forwards"],
                "flushes": st["flushes"],
                "cpi": round(cycles / n, 4) if n else 0,
                "efficiency": round(100.0 * (n + 4) / cycles, 2) if cycles and n else 0,
                "timeNs": round(cycles * clock_ns, 4),
                "speedup": round(base_cycles / cycles, 4) if cycles else 0,
                "speedupVsUnpipelined": round(5 * n / cycles, 4) if cycles else 0,
            }
        )
    finals = {k: (r["finalRegs"], r["finalMemory"]) for k, r in results.items()}
    consistent = all(v == finals["1"] for v in finals.values())
    return {
        "ok": True,
        "modes": results,
        "comparison": comparison,
        "clockPeriodNs": clock_ns,
        "statesConsistent": consistent,
    }


if __name__ == "__main__":  # quick manual check: python simulator_service.py < prog.asm
    print(json.dumps(simulate_all(sys.stdin.read(), {})["comparison"], indent=2))
