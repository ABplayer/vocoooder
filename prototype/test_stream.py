import unittest

import numpy as np

from demo import fixtures
from library_bank import transitions
from render import SR, bank
from stream import Engine, offline


class StreamTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.x, voice = fixtures()
        cls.bank = bank(voice)

    def test_block_invariance_and_attacks(self):
        y, log = offline(Engine(self.bank), self.x)
        other = Engine(self.bank).process(self.x)
        np.testing.assert_array_equal(y, other)
        self.assertEqual(len(log['events']), 4)
        times = [e['block_end_s'] for e in log['events']]
        np.testing.assert_allclose(times, [.13, .58, 1.13, 2.33], atol=.002)
        self.assertLess(abs(y[int(2.14*SR):int(2.3*SR)]).max(), 1e-4)
        self.assertTrue(np.isfinite(y).all())

    def test_output_follows_bend(self):
        # Check the synthesized audio independently of the tracker.
        t = np.arange(SR) / SR
        y = Engine([(0, np.sin(2*np.pi*240*t), 240)]).process(self.x)
        for start, hz in [(.25, 220), (.72, 220), (1.21, 247), (1.93, 277), (2.55, 82)]:
            seg = y[round(start*SR):round((start+.12)*SR)]
            spec = abs(np.fft.rfft(seg*np.hanning(len(seg)), SR))
            self.assertAlmostEqual(spec.argmax(), hz, delta=1)

    def test_silence_noise_and_one_shot(self):
        engine = Engine([(0, np.ones(2400)*.4, None)])
        self.assertFalse(engine.process(np.zeros(2048)).any())
        self.assertFalse(engine.process(np.random.default_rng(9).normal(0, .15, SR)).any())
        engine.process(np.zeros(4800))
        y = engine.process(self.x[:SR//2])
        self.assertEqual(engine.count, 1)
        self.assertGreater(y.max(), .1)
        self.assertFalse(y[SR//4:].any())

    def test_connected(self):
        voice = fixtures()[1].reshape(3, -1)[:, :19200].flatten()
        np.testing.assert_allclose(transitions(voice), [19200, 38400], atol=.04*SR)
        t = np.arange(SR) / SR
        self.assertEqual(transitions(np.sin(2*np.pi*220*t)), [])
