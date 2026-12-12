#!/usr/bin/env python3
"""PulseGuard host analyzer (Developer Tooling companion).

Reads a PulseGuard JSON report (from the simulator or copied off a QNX
target) and prints a deadline-compliance verdict per channel. Exit code
is non-zero when any channel is CRITICAL/SAFE_STOP, so it can gate CI
or a bring-up script. Stdlib only; runs on the Linux/macOS/Windows host.
SPDX-License-Identifier: MIT
"""
import json
import sys

SEVERITY = {"OK": 0, "WARN": 1, "CRITICAL": 2, "SAFE_STOP": 3}


def analyze(report):
    rows, worst = [], "OK"
    for ch in report.get("channels", []):
        beats = max(ch.get("beats", 0), 1)
        miss_rate = ch.get("missed", 0) / beats
        deadline = ch.get("deadline_us", 0)
        p95 = ch.get("jitter_p95_us", 0)
        margin = deadline - p95  # headroom before p95 jitter eats deadline
        verdict = ch.get("state", "OK")
        if SEVERITY.get(verdict, 0) > SEVERITY[worst]:
            worst = verdict
        rows.append({
            "name": ch.get("name", "?"), "state": verdict,
            "miss_rate_pct": round(100 * miss_rate, 2),
            "p95_us": p95, "deadline_us": deadline,
            "margin_us": margin,
            "advice": ("increase period/deadline or fix producer scheduling"
                       if margin < 0 else "deadline headroom OK"),
        })
    return {"system_state": report.get("system_state", worst),
            "worst_channel_state": worst, "channels": rows,
            "gate_pass": SEVERITY[worst] < SEVERITY["CRITICAL"]}


def main(argv):
    if len(argv) != 2:
        print("usage: analyze.py REPORT.json", file=sys.stderr)
        return 2
    with open(argv[1], encoding="utf-8") as fh:
        result = analyze(json.load(fh))
    print(f"system={result['system_state']} worst={result['worst_channel_state']} "
          f"gate={'PASS' if result['gate_pass'] else 'FAIL'}")
    for r in result["channels"]:
        print(f"  {r['name']:<16} {r['state']:<9} miss={r['miss_rate_pct']:>6}% "
              f"p95={r['p95_us']}us deadline={r['deadline_us']}us "
              f"margin={r['margin_us']}us  {r['advice']}")
    return 0 if result["gate_pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
