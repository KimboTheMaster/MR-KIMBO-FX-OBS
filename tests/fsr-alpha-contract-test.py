"""Static shader wiring + CPU reference tests for alpha-aware FSR edge policy.
These checks do NOT execute an OBS GPU shader; visual OBS QA is still required.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
UP = (ROOT / "data/effects/mkfx-upscale.effect").read_text(encoding="utf-8")
RC = (ROOT / "data/effects/mkfx-fsr-rcas.effect").read_text(encoding="utf-8")
UP_C = (ROOT / "src/plugin-upscale.c").read_text(encoding="utf-8")
RC_C = (ROOT / "src/plugin-rcas.c").read_text(encoding="utf-8")


def premultiply(sample):
    r, g, b, a = sample
    return (r * a, g * a, b * a, a)


def premultiplied_bilinear(samples, x, y):
    """Bilinear reconstruction of the premultiplied OBS filter texture."""
    weights = ((1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y)
    return tuple(sum(sample[channel] * weight for sample, weight in zip(samples, weights))
                 for channel in range(4))


class FsrAlphaContract(unittest.TestCase):
    def test_shader_wiring(self):
        self.assertIn("uniform float protect_alpha;", UP)
        self.assertIn("uniform float protect_alpha;", RC)
        self.assertIn("lerp(lerp(f,g,pp.x),lerp(j,k,pp.x),pp.y)", UP)
        self.assertIn("alpha_min<0.999", UP)
        self.assertIn("alpha_min<0.999", RC)
        self.assertEqual(UP.count("fsr_tap(acc"), 12)
        self.assertIn("return bilinear;", UP)
        self.assertIn("return e;", RC)
        self.assertIn("mkfx_end_premultiplied", UP_C)
        self.assertIn("mkfx_end_premultiplied", RC_C)
        self.assertIn("obs_properties_add_bool(p, \"protect_alpha\"", UP_C)
        self.assertIn('obs_properties_add_bool(p,"protect_alpha"', RC_C)
        self.assertIn("mkfx_upscale_needs_render", UP_C)

    def test_transparent_red_does_not_bleed_into_opaque_blue(self):
        samples = ((1, 0, 0, 0), (0, 0, 1, 1),
                   (1, 0, 0, 0), (0, 0, 1, 1))
        result = premultiplied_bilinear(tuple(map(premultiply, samples)), 0.5, 0.5)
        for got, expected in zip(result, (0, 0, 0.5, 0.5)):
            self.assertAlmostEqual(got, expected, places=6)

    def test_fully_transparent_is_black_transparent(self):
        samples = (premultiply((1, 0, 0, 0)),) * 4
        self.assertEqual(premultiplied_bilinear(samples, 0.3, 0.6), (0, 0, 0, 0))

    def test_semitransparent_blue_tracks_coverage(self):
        samples = ((0, 0, 0, 0), (0, 0, 0.5, 0.5)) * 2
        self.assertEqual(premultiplied_bilinear(samples, 0.5, 0.5), (0, 0, 0.25, 0.25))

    def test_opaque_matches_regular_bilinear(self):
        samples = ((1, 0, 0, 1), (0, 1, 0, 1),
                   (0, 0, 1, 1), (1, 1, 1, 1))
        result = premultiplied_bilinear(samples, 0.25, 0.75)
        weights = (0.1875, 0.0625, 0.5625, 0.1875)
        expected = tuple(sum(s[i] * w for s, w in zip(samples, weights))
                         for i in range(3)) + (1,)
        for got, want in zip(result, expected):
            self.assertAlmostEqual(got, want, places=6)


if __name__ == "__main__":
    unittest.main()
