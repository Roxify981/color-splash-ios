#!/usr/bin/env python3
"""Summarize paired BEFORE/AFTER load measurements, not synthetic speed claims."""
import csv
from collections import defaultdict
import math
import statistics
import sys


def report(rows):
    by = defaultdict(dict)
    for row in rows:
        # pair = same device/title revision, scene, cache state and trial ID.
        k = tuple(row[n].strip() for n in ("device", "title_revision", "scene", "cache", "pair"))
        variant = row["variant"].strip()
        seconds = float(row["seconds_to_playable"])
        if not all(k) or k[3] not in ("cold", "warm") or variant not in ("before", "after"):
            raise ValueError("missing identifiers, unknown cache treatment or unknown variant")
        if not math.isfinite(seconds) or seconds <= 0 or variant in by[k]:
            raise ValueError("invalid measurement or duplicate paired trial")
        by[k][variant] = seconds
    grouped = defaultdict(list)
    for k, values in by.items():
        if set(values) != {"before", "after"}:
            raise ValueError("missing matched counterpart: " + repr(k))
        grouped[k[:-1]].append((values["before"], values["after"]))
    if not grouped:
        raise ValueError("no observations")
    output = []
    for k, group in sorted(grouped.items()):
        baseline, new = zip(*group)
        savings = [a-b for a,b in group]
        n = len(group)
        p95=lambda s: sorted(s)[math.ceil(.95*n)-1]
        output.append((k, n, statistics.median(baseline), p95(baseline),
                       statistics.median(new), p95(new), statistics.median(savings),
                       sum(v>0 for v in savings), n >= (10 if k[-1]=="cold" else 20)))
    return output


if __name__ == "__main__":
    if len(sys.argv)!=2:
        sys.exit("usage: python3 compare_loads.py paired-trials.csv")
    try:
        with open(sys.argv[1],newline="",encoding="utf-8-sig") as f:
            rows = report(csv.DictReader(f))
        for k,n,b,pb,a,pa,s,w,enough in rows:
            print(" / ".join(k), f"| n={n}, before median/P95 {b:.3f}/{pb:.3f}s,",
                  f"after {a:.3f}/{pa:.3f}s, median paired saving {s:+.3f}s,",
                  f"after faster in {w}/{n}; {'meets' if enough else 'BELOW'} trial-count target.")
        print("Descriptive measurements only. Validate identical gameplay outputs and comparable cache conditions.")
    except (OSError,KeyError,TypeError,ValueError,AttributeError) as e:
        sys.exit(f"FAIL: {e}")
