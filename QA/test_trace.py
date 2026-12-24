"""Synthetic fixtures test the checker only. This is not a device capture."""
import unittest
from verify_trace import compare, TraceError


def fixture(fps=60, tps=30):
    return dict(build="synthetic", scenario="synthetic", device="synthetic",
                native_tps=tps, requested_fps=fps, duration_s=10,
                first_scene="game", source="gamepad", tv_enabled=False, launch_actions=[],
                ticks=[[(i+.5)/tps, str(i)] for i in range(10*tps)],
                frames=[[(i+.5)/fps, float(i)/fps] for i in range(10*fps)])


class TraceTests(unittest.TestCase):
    def test_30_and_60_hz_fixed_simulation(self):
        for tps in (30,60):
            with self.subTest(tps=tps):
                compare(fixture(60,tps), fixture(120,tps), tps)

    def rejects(self, fn):
        base, high = fixture(), fixture(120)
        fn(high)
        with self.assertRaises(TraceError):
            compare(base, high, 30)

    def test_false_120(self):
        self.rejects(lambda h: h.update(frames=h["frames"][::2]))

    def test_duplicated_poses(self):
        self.rejects(lambda h: h.update(frames=[[t, i//4] for i,(t,_) in enumerate(h["frames"])]))

    def test_speedup(self):
        self.rejects(lambda h: h.update(ticks=fixture(tps=60)["ticks"]))

    def test_several_ticks_per_presentation(self):
        base, high = fixture(30,60), fixture(120,60)
        for i,tick in enumerate(base["ticks"]):
            tick[0] = (i//2+1)/30
        compare(base,high,60)

    def test_bursty_simulation_at_matching_average(self):
        self.rejects(lambda h: h.update(ticks=[[9.,s] for t,s in h["ticks"]]))

    def test_diverged_state(self):
        self.rejects(lambda h: h["ticks"][150].__setitem__(1,"different-state"))

    def test_launcher(self):
        self.rejects(lambda h: h.update(launch_actions=["start"]))

    def test_tv(self):
        self.rejects(lambda h: h.update(tv_enabled=True))

    def test_frame_hitch(self):
        self.rejects(lambda h: h["frames"].__delitem__(slice(500,505)))

    def test_reordered_frames(self):
        self.rejects(lambda h: h["frames"].reverse())

    def test_wrong_source(self):
        self.rejects(lambda h: h.update(source="tv"))

    def test_mismatched_capture(self):
        self.rejects(lambda h: h.update(scenario="different-level"))


if __name__ == "__main__":
    unittest.main()
