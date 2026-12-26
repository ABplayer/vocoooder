# SPDX-License-Identifier: GPL-2.0-only
"""Offline regression tests. Run with python -m unittest discover -s sampler."""
import unittest

import numpy as np

from prepare import SR, sustain, vowel_center


class VowelTest(unittest.TestCase):
    def setUp(self):
        # Test tones with identical pitch and different spectral envelopes.
        self.t = np.arange(SR // 4) / SR
        self.phase = 2 * np.pi * 196 * self.t

    def test_reject_noise_onset_and_silent_tail(self):
        t = self.t
        noise = np.random.default_rng(92).standard_normal(len(t))
        clip = np.where(t < .055, noise, np.where(t < .18, np.sin(self.phase), 0.))
        center = vowel_center(clip, 196, 1.)
        self.assertTrue(.075 < center / SR < .16)

    def test_manual_point_tracks_offline_stretch(self):
        clip = np.sin(self.phase)
        self.assertEqual(vowel_center(clip, 196, 1.5, 80), 5760)
        for point in (0, 200, np.nan):
            with self.assertRaises(ValueError):
                vowel_center(clip, 196, 1.5, point)
        with self.assertRaises(ValueError):
            vowel_center(np.zeros_like(clip), 196, 1.)
        with self.assertRaises(ValueError):
            vowel_center(np.zeros_like(clip), 196, 1., 110)

    def test_distinct_vowels_and_stable_loop(self):
        for harmonic in (5, 16):
            x = .14 * np.sin(self.phase) + .8 * np.sin(harmonic * self.phase)
            x[self.t < .04] = np.sin(34 * self.phase[self.t < .04])
            y, start, end = sustain(x, 196., x, 196., SR // 8)
            self.assertTrue(np.isfinite(y).all())
            self.assertLessEqual(np.max(abs(y)), .841)
            self.assertEqual(y[start-1], y[end-1])
            np.testing.assert_array_equal(y[start:start+4], y[end:end+4])
            loop = y[start:end]
            self.assertLess(abs(np.std(loop) - .141), .025)
            # No repeated onset. The strong vowel band must remain dominant.
            freq = np.fft.rfftfreq(len(loop), 1 / SR)
            power = abs(np.fft.rfft(loop))**2
            target = power[abs(freq - harmonic * 196) < 350].sum()
            self.assertGreater(target, .45 * power.sum())
            self.assertLess(power[freq > 5700].sum(), .02 * target)
            for part in np.array_split(loop, 10):
                self.assertGreater(np.std(part), .06)
