"""Regression tests for missing pitch marks and the guitar-controlled release."""
import unittest
import numpy as np
from render import SR
from stream import Engine


def tone(ms, hz=220):
    return .5*np.sin(2*np.pi*hz*np.arange(ms*48)/SR)


class SustainTests(unittest.TestCase):
    def setUp(self):
        self.no_root = [(0, tone(90, 300), None)]

    def test_no_minimum_note_length(self):
        for length in (40, 55, 85, 95, 125, 230, 1100):
            with self.subTest(ms=length):
                engine = Engine(self.no_root)
                active = engine.process(tone(length))
                self.assertEqual(engine.rescuing, length>=125)
                wet = np.r_[active, engine.process(np.zeros(4800))]
                on = np.flatnonzero(abs(wet) > .002)
                duration = (on[-1] - on[0] + 1) / 48
                self.assertLessEqual(duration, length)
                self.assertGreater(duration, length-8)
                self.assertFalse(wet[(length+25)*48:].any())
                self.assertFalse(engine.rescuing)
                self.assertEqual(engine.count, 1)

    def test_pitch_and_bend_without_marks(self):
        e = Engine(self.no_root)
        e.process(tone(300))
        for hz in (220, 247, 294):
            y = e.process(tone(300, hz))
            w = y[-SR//5:]
            f = abs(np.fft.rfft(w*np.hanning(len(w)), SR))
            self.assertAlmostEqual(float(f.argmax()), hz, delta=1)
            self.assertGreater(np.std(w), .04)
        self.assertEqual(e.count, 1)

    def test_repick_cancels_tail(self):
        e = Engine(self.no_root + [(0, tone(150, 440), 440)])
        e.process(tone(300))
        self.assertTrue(e.rescuing)
        gap = e.process(np.zeros(48*30))
        self.assertFalse(gap[-240:].any())
        for i in range(5):
            y = e.process(np.r_[tone(65),np.zeros(48*35)])
            self.assertEqual(e.count, i+2)
            self.assertFalse(e.rescuing)
            self.assertFalse(y[-480:].any())
            self.assertGreater(np.std(y[1600:3000]), .02)

    def test_ten_ms_gap_rearms_after_loud_note(self):
        e = Engine(self.no_root)
        x = np.concatenate([np.r_[amp*tone(80), np.zeros(480)]
                            for amp in (1., .4, .8, 1., .5)])
        y = e.process(x)
        self.assertEqual(e.count, 5)
        for segment in y.reshape(5, -1):
            self.assertGreater(np.std(segment[1800:3000]), .02)

    def test_noise_cannot_latch_tail(self):
        e = Engine(self.no_root)
        e.process(tone(300))
        self.assertTrue(e.rescuing)
        y = e.process(np.random.default_rng(2).normal(0, .03, SR//2))
        self.assertFalse(y[SR//10:].any())
        self.assertFalse(e.rescuing)

    def test_normal_voice_and_padded_sample(self):
        regular = Engine([(0, tone(160), 220)])
        regular.process(tone(500))
        self.assertFalse(regular.rescuing)
        for root in (None, 220):
            e = Engine([(0, np.r_[tone(50),np.zeros(48000)], root)])
            y = e.process(tone(500))
            self.assertTrue(e.rescuing)
            self.assertGreater(np.std(y[-4800:]), .035)

    def test_short_dip_does_not_end_note(self):
        e = Engine(self.no_root)
        e.process(tone(300))
        e.process(np.zeros(240))
        y = e.process(tone(100))
        self.assertTrue(e.rescuing)
        self.assertGreater(np.std(y[-2400:]), .035)
        self.assertEqual(e.count, 1)
