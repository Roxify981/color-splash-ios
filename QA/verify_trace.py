#!/usr/bin/env python3
"""Compare two real, foreground, continuous-motion captures. No third-party dependencies."""
import argparse
import json
import math
import sys


class TraceError(ValueError):
    pass


def require(ok, message):
    if not ok:
        raise TraceError(message)


def scalar(n):
    return type(n) in (int, float) and math.isfinite(n)


def run_check(run, expected_tps):
    for field in ("build", "scenario", "device", "native_tps", "requested_fps",
                  "duration_s", "first_scene", "source", "tv_enabled", "launch_actions",
                  "ticks", "frames"):
        require(field in run, f"missing {field}")
    require(all(isinstance(run[k], str) and run[k].strip() for k in ("build", "scenario", "device")),
            "missing run identity")
    require(type(run["native_tps"]) is int and run["native_tps"] == expected_tps,
            "tick configuration differs from independently verified native rate")
    target = run["requested_fps"]
    require(type(target) is int and target in (30, 60, 120), "unexpected presentation target")
    seconds = run["duration_s"]
    require(scalar(seconds) and seconds >= 10, "need at least 10 seconds of uninterrupted motion")
    require(run["first_scene"] == "game" and run["launch_actions"] == [],
            "not automatic cold launch directly to the game")
    require(run["source"] == "gamepad" and run["tv_enabled"] is False, "not GamePad-only")

    ticks = run["ticks"]
    frames = run["frames"]
    require(isinstance(ticks, list) and isinstance(frames, list), "events must be lists")
    require(abs(len(ticks) - seconds * expected_tps) <= 1, "simulation count changed vs wall time")
    require(abs(len(frames) / seconds - target) <= target * .02, "actual presented FPS misses 2% average target")
    previous, states = -1., []
    # tick events: [measurement-relative monotonic seconds, normalized end-of-tick state]
    for tick in ticks:
        require(isinstance(tick, list) and len(tick) == 2, "malformed tick")
        t, state = tick
        require(scalar(t) and 0 <= t <= seconds and t >= previous, "invalid tick timestamp")
        require(isinstance(state, str) and state, "missing simulation snapshot")
        # Several native ticks can share one presentation callback's timestamp.
        # Reject a foreground run that stalls and bursts ticks while its average looks right.
        require(abs((len(states)+1) - t*expected_tps) <= max(3, math.ceil(.080*expected_tps)),
                "simulation steps bunch up or drift against wall time")
        previous = t
        states.append(state)

    previous, last_x, distinct, gaps = -1., None, 0, []
    for frame in frames:
        require(isinstance(frame, list) and len(frame) == 2, "malformed frame")
        t, x = frame  # actual drawable presentation time; rendered screen-space anchor
        require(scalar(t) and 0 <= t <= seconds and t > previous and scalar(x),
                "invalid presented-frame sample")
        if last_x is not None:
            distinct += int(abs(x - last_x) > 1e-6)
            gaps.append(t - previous)
        previous, last_x = t, x
    require(gaps and max(frames[0][0], seconds - frames[-1][0]) < 2.5 / target,
            "missing frames at capture edge")
    # In this fixture an identifiable object moves continuously; a frame ID is not a position.
    require(distinct >= (len(frames)-1)*.95, "repeated poses masquerade as fresh motion")
    gaps.sort()
    p95 = gaps[math.ceil(.95 * len(gaps)) - 1]
    require(p95 <= 1.5 / target, "95th-percentile frame gap exceeds 1.5 refresh periods")
    require(max(gaps) <= 3.5 / target, "foreground hitch exceeds 3.5 refresh periods")
    return states, (len(frames)/seconds, len(ticks)/seconds, p95*1000)


def compare(base, high, expected_tps):
    require(expected_tps in (30, 60), "supply validated 30 or 60 tick baseline")
    a, stats_a = run_check(base, expected_tps)
    b, stats_b = run_check(high, expected_tps)
    require(base["requested_fps"] in (30, 60) and high["requested_fps"] == 120,
            "compare a standard run to a 120-fps run")
    for k in ("build", "device", "scenario", "duration_s", "native_tps"):
        require(base[k] == high[k], f"comparison changes {k}")
    require(a == b, "gameplay state diverges on identical tick-stamped replay")
    return stats_a, stats_b


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--native-tps", type=int, choices=(30, 60), required=True)
    p.add_argument("standard")
    p.add_argument("high")
    argv = p.parse_args()
    try:
        with open(argv.standard, encoding="utf8") as f:
            baseline = json.load(f)
        with open(argv.high, encoding="utf8") as f:
            high = json.load(f)
        results = compare(baseline, high, argv.native_tps)
    except (OSError, ValueError, TypeError, KeyError, OverflowError) as error:
        sys.exit(f"FAIL: {error}")
    for label, stats in zip(("standard", "high"), results):
        print(f"{label}: {stats[0]:.2f} presented FPS, {stats[1]:.2f} TPS, {stats[2]:.2f} ms P95.")
    print("Trace pair passed. This is not an IPA/installability check.")
