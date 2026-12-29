#!/usr/bin/env python3
"""Stillz: build and run the engine measurements (tests/probe.cpp)."""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
py = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else ""))
exe = os.path.join(PROJ, "build", "probe.exe")
os.makedirs(os.path.dirname(exe), exist_ok=True)
subprocess.run([py, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", "probe.cpp"), "-o", exe], check=True)
SECTIONS = 8
with ThreadPoolExecutor(6) as pool:
    done = list(pool.map(lambda k: subprocess.run([exe, str(k)], capture_output=True, text=True), range(SECTIONS)))
for r in done:
    print(r.stdout, end="")
bad = [k for k, r in enumerate(done) if r.returncode]
print("run_tests: " + ("FAILED sections %s" % bad if bad else "all sections pass"))
sys.exit(1 if bad else 0)
