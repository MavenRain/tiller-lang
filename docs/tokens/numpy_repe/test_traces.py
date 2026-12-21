# [allow-script] Requested NumPy comparison library.
"""Importable unittest cases for the NumPy reference library."""

import json
import unittest
from pathlib import Path

import numpy as np

from .base import Llama
from .g1 import g1
from .g2 import g2
from .g3 import g3
from .g4 import g4
from .g5 import g5


class Traces(unittest.TestCase):
    def test_five_tasks(self):
        root = Path(__file__).resolve().parents[3]
        model = Llama(root / "build/llama.gguf")
        values = [
            {"direction": g1(model)[1]},
            dict(zip(("hidden", "score", "threshold", "vote"), g2(model), strict=True)),
            dict(zip(("shifted", "original", "changed"), g3(model), strict=True)),
            dict(zip(("residual", "remaining"), g4(model), strict=True)),
            dict(zip(("clean", "leakage"), g5(model), strict=True)),
        ]
        for grade, result in enumerate(values, 1):
            with self.subTest(grade=grade):
                path = root / "examples/skill" / f"g{grade}.run.json"
                trace = json.loads(path.read_bytes())["trace"]
                self.assertEqual(list(result), [row["name"] for row in trace])
                for row in trace:
                    value = np.asarray(result[row["name"]])
                    if "rank" in row:
                        self.assertEqual(int(value), row["rank"])
                        self.assertEqual(row["size"], 2 if row["name"] == "vote" else 8)
                    else:
                        self.assertEqual((row["bits"], row["scale"]), (16, 11))
                        self.assertEqual(list(reversed(value.shape)), row["shape"])
                        self.assertEqual(value.ravel().tolist(), row["raw"])
