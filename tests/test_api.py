"""Integration tests for the Flask API + C++ engine (run: python tests/test_api.py)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "backend"))
from app import app  # noqa: E402

LECTURE = """lw  $t1, 0($t0)
lw  $t2, 4($t0)
add $t3, $t1, $t2
sw  $t3, 12($t0)
lw  $t4, 8($t0)
add $t5, $t1, $t4
sw  $t5, 16($t0)
"""


class ApiTests(unittest.TestCase):
    def setUp(self):
        self.c = app.test_client()

    def sim(self, code, **extra):
        r = self.c.post("/api/simulate", json={"code": code, **extra})
        return r.status_code, r.get_json()

    def test_health(self):
        r = self.c.get("/api/health")
        self.assertEqual(r.status_code, 200)
        self.assertTrue(r.get_json()["engine"])

    def test_index_served(self):
        r = self.c.get("/")
        self.assertEqual(r.status_code, 200)
        self.assertIn(b"MIPS Pipeline Simulator", r.data)
        self.assertEqual(self.c.get("/js/app.js").status_code, 200)

    def test_lecture_four_modes(self):
        code, d = self.sim(LECTURE, registers={"8": 64}, memory={"64": 10, "68": 20, "72": 30})
        self.assertEqual(code, 200)
        cyc = {c["mode"]: c["cycles"] for c in d["comparison"]}
        self.assertEqual(cyc["1"], 23)  # slide 13
        self.assertEqual(cyc["2"], 13)  # slide 15
        self.assertEqual(cyc["4"], 11)  # slide 21: two fewer than forwarding
        self.assertLess(cyc["3"], cyc["1"])
        self.assertTrue(d["statesConsistent"])
        final_mem = dict(map(tuple, d["modes"]["4"]["finalMemory"]))
        self.assertEqual(final_mem[76], 30)
        self.assertEqual(final_mem[80], 40)
        self.assertAlmostEqual(d["comparison"][3]["speedup"], round(23 / 11, 4))

    def test_metrics_formulas(self):
        _, d = self.sim("add $s0, $t0, $t1\nsub $t2, $s0, $t3\n", clockPeriodNs=2)
        m1 = d["comparison"][0]
        self.assertEqual(m1["cycles"], 9)
        self.assertEqual(m1["instructions"], 2)
        self.assertAlmostEqual(m1["cpi"], 4.5)
        self.assertAlmostEqual(m1["timeNs"], 18)
        self.assertAlmostEqual(m1["efficiency"], round(100 * 6 / 9, 2))

    def test_single_mode(self):
        r = self.c.post("/api/simulate", json={"code": "lw $t0, 0($t1)\nadd $t2, $t0, $t3\n", "mode": "2"})
        d = r.get_json()
        self.assertEqual(d["stats"]["stalls"], 1)
        self.assertEqual(d["forwardEvents"][0]["path"], "MA/WR → EX")

    def test_validation_errors(self):
        r = self.c.post("/api/validate", json={"code": "add $t0, $t1\nfoo $t1\n"})
        d = r.get_json()
        self.assertFalse(d["ok"])
        self.assertEqual([e["line"] for e in d["errors"]], [1, 2])
        _, d2 = self.sim("beq $t0, $t1, missing\n")
        self.assertFalse(d2["ok"])

    def test_bad_requests(self):
        self.assertEqual(self.c.post("/api/simulate", data="nope", content_type="text/plain").status_code, 400)
        self.assertEqual(self.c.post("/api/simulate", json={"code": 5}).status_code, 400)
        self.assertEqual(self.c.post("/api/simulate", json={"code": "nop", "mode": "9"}).status_code, 400)
        self.assertEqual(self.c.post("/api/simulate", json={"code": "nop\n" * 20000}).status_code, 400)

    def test_runtime_error_reported(self):
        _, d = self.sim("lw $t0, 3($zero)\n")
        self.assertIn("Unaligned", d["modes"]["1"]["runtimeError"])

    def test_infinite_loop_guard(self):
        _, d = self.sim("top: j top\n", maxCycles=100)
        self.assertTrue(d["modes"]["1"]["stats"]["truncated"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
