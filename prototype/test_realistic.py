# SPDX-License-Identifier: GPL-2.0-only
"""Synthetic low-string and ambiguous attack regressions. No session media."""
import unittest
import numpy as np
from stream import Engine
from render import SR


class LowStringTests(unittest.TestCase):
    def setUp(self):
        t = np.arange(SR) / SR
        self.tone = lambda f: np.sin(2 * np.pi * f * t)
        self.bank = [(0, .6*self.tone(320)[:7200], 320)]
        self.bass = .08*self.tone(80)+.07*self.tone(160)+.05*self.tone(240)

    def test_low_note_does_not_cycle_slices(self):
        for mode in (True, False):
            e = Engine(self.bank, vocoder=mode)
            y = e.process(self.bass)
            self.assertEqual(e.count, 1)
            self.assertGreater(np.std(y[-4800:]), .01)
            self.assertFalse(e.process(np.zeros(4800))[-2400:].any())

    def test_ringing_string_does_not_end_psola(self):
        e = Engine(self.bank)
        y = e.process(self.bass + .08*self.tone(121))
        blocks = y[4800:].reshape(-1, 960)
        self.assertGreater(np.std(blocks, axis=1).min(), .003)
        self.assertLessEqual(e.count, 2)

    def test_tonal_recovery_after_noisy_attack(self):
        e = Engine(self.bank)
        e.process(np.random.default_rng(3).normal(0, .12, 4800))
        self.assertEqual(e.count, 0)
        y = e.process(self.bass[:9600])
        self.assertEqual(e.count, 1)
        self.assertGreater(np.std(y[-4800:]), .01)
