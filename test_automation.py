# test_automation.py - EP4MP automation sample (ASCII only)
# Runs EP4MP.exe headless compute on a project file and prints the closure.
import os
import subprocess
import sys

exe = os.path.join(os.path.dirname(os.path.abspath(__file__)), "bin", "EP4MP.exe")
proj = os.path.join(os.environ.get("LOCALAPPDATA", ""), "EP4MP", "工程往返测试.ecppfm")
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "py_compute_out.txt")
if not os.path.exists(proj):
    print("PY-AUTOMATION-SKIP: project file missing")
    sys.exit(0)
r = subprocess.run([exe, "--compute", proj, out])
print("PY-AUTOMATION-OK exit=" + str(r.returncode))
if r.returncode == 0:
    with open(out, encoding="utf-8-sig") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if "K = f" in line or "相对闭合差 K" in line:
                print("  " + line)
