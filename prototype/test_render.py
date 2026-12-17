import unittest
import numpy as np
from demo import fixtures
from render import SR, bank, render, track


class Sampler(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.x, cls.y = fixtures()
        cls.wet, cls.events = render(cls.x, cls.y)

    def test_onsets_and_wrap(self):
        self.assertEqual([e['syllable'] for e in self.events], [1, 2, 3, 1])
        np.testing.assert_allclose([e['start'] for e in self.events],
                                   [.1, .55, 1.1, 2.3], atol=.01)

    def test_output_frequency(self):
        for t, target in [(.24, 220), (.69, 220), (1.2, 246.94), (1.86, 277.18), (2.56, 82.41)]:
            segment = self.wet[round(t*SR):round((t+.12)*SR)]
            spec = abs(np.fft.rfft(segment * np.hanning(len(segment)), SR))
            peak = np.argmax(spec[round(target)-12:round(target)+13]) + round(target)-12
            self.assertGreater(spec[peak], .015 * max(spec))
            self.assertAlmostEqual(peak, target, delta=1.5)
            self.assertAlmostEqual(np.median(track(segment)), target, delta=1.5)

    def test_gate(self):
        self.assertEqual(len(self.wet), len(self.x))
        self.assertFalse(self.wet[round(2.09*SR):round(2.29*SR)].any())
        self.assertTrue(np.isfinite(self.wet).all())

    def test_noisy_attack_does_not_advance(self):
        x = self.x.copy()
        x[:3000] = np.random.default_rng(6).normal(0, .1, 3000)
        self.assertEqual(render(x, self.y)[1], self.events)

    def test_manual(self):
        joined = self.y.reshape(3, -1)[:, :19200].flatten()
        self.assertEqual(len(bank(joined, [.4, .8])), 3)
        with self.assertRaises(ValueError):
            bank(joined, [.8, .4])

    def test_silence(self):
        self.assertEqual(render(np.zeros(SR), self.y)[1], [])
        with self.assertRaises(ValueError):
            bank(np.zeros(SR))
