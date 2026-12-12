#!/usr/bin/env python3
"""Tests for tools/analyze.py. Run: python3 tests/test_analyze.py"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
from analyze import analyze  # noqa: E402

ok = analyze({"system_state": "OK", "channels": [
    {"name": "enc", "state": "OK", "beats": 100, "missed": 0,
     "jitter_p95_us": 64, "deadline_us": 200}]})
assert ok["gate_pass"] and ok["channels"][0]["margin_us"] == 136, ok

bad = analyze({"system_state": "SAFE_STOP", "channels": [
    {"name": "enc", "state": "SAFE_STOP", "beats": 100, "missed": 8,
     "jitter_p95_us": 512, "deadline_us": 200},
    {"name": "imu", "state": "WARN", "beats": 50, "missed": 1,
     "jitter_p95_us": 128, "deadline_us": 1000}]})
assert not bad["gate_pass"] and bad["worst_channel_state"] == "SAFE_STOP", bad
assert bad["channels"][0]["miss_rate_pct"] == 8.0, bad
assert "fix producer" in bad["channels"][0]["advice"], bad
assert analyze({"channels": []})["gate_pass"]
print("PASS: analyze.py checks")
