# SPDX-License-Identifier: GPL-2.0-only
"""Synthetic checks of the 2.5 sidechain. No private recordings required."""
import ctypes as ct
import unittest
import numpy as np
from stream import Engine
from render import SR


class AdaptiveTests(unittest.TestCase):
    def setUp(self):
        self.t = np.arange(SR)/SR
        self.bank = [(0, .55*np.sin(2*np.pi*330*self.t[:7200]), 330)]

    def test_mains_and_release(self):
        noise = np.random.default_rng(1).normal(0, .00012, SR)
        for f in (50, 60, 59.9, 50.1):
            for mode in (False, True):
                e = Engine(self.bank, vocoder=mode)
                hum = .01414*np.sin(2*np.pi*f*self.t+1.5)+noise
                self.assertFalse(e.process(hum).any())
                self.assertEqual(e.count, 0)
                wet = e.process(hum[:9600]+.03*np.sin(2*np.pi*220*self.t[:9600]))
                self.assertGreater(np.std(wet[3000:]), .002)
                tail = e.process(hum[9600:])
                self.assertFalse(tail[4800:].any())

    def test_weak_and_low(self):
        for f in (55, 61.74, 73.42, 82.41, 220, 987.77, 1318.51):
            phase = 2*np.pi*f*self.t[:12000]
            for mode in (False, True):
                e = Engine(self.bank, vocoder=mode)
                y = e.process(.013*(np.sin(phase)+.4*np.sin(2*phase)))
                self.assertEqual(e.count, 1, (f, mode))
                self.assertGreater(np.std(y[-4800:]), .001)
                self.assertLess(abs(e.hz.value/f-1), .03)

    def test_fixed_gate_switch(self):
        e = Engine(self.bank, gate=.012, vocoder=True)
        e.lib.engine_auto_gate.argtypes = [ct.c_void_p, ct.c_int]
        e.lib.engine_auto_gate.restype = None
        weak = .011*np.sin(2*np.pi*220*self.t[:4800])
        e.lib.engine_auto_gate(e.ptr, 0)
        self.assertFalse(e.process(weak).any())
        e.process(np.zeros(4800))
        e.lib.engine_auto_gate(e.ptr, 1)
        self.assertTrue(e.process(weak).any())

    def test_repeated_bright_attacks(self):
        for f in (82.41, 220, 659.26):
            x = .12*np.sin(2*np.pi*f*self.t[:38400])
            rng = np.random.default_rng(9)
            for j in range(8):
                x[4800*j:4800*j+240] += rng.normal(0,.025 if j%2 else .08,240)
            e = Engine(self.bank, vocoder=True)
            e.process(x)
            self.assertEqual(e.count, 8)
