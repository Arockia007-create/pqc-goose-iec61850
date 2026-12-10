"""Records the hardware/software environment of a benchmark run as JSON (stdout)."""
import json, os, platform, re, subprocess

def sh(c):
    try:
        return subprocess.run(c, shell=True, capture_output=True, text=True, timeout=20).stdout.strip()
    except Exception:
        return ""

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cpu = sh("grep -m1 'model name' /proc/cpuinfo").split(":", 1)[-1].strip()
flags = sh("grep -m1 flags /proc/cpuinfo")
oqs_cfg = open(os.path.join(root, "deps/include/oqs/oqsconfig.h")).read()
mk = open(os.path.join(root, "Makefile")).read()
env = {
    "cpu": cpu,
    "cores": os.cpu_count(),
    "cpu_features": [f for f in ["aes", "avx2", "avx512f", "sha_ni", "bmi2"] if re.search(r"\b%s\b" % f, flags)],
    "memory_gb": round(os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES") / 2**30, 1),
    "kernel": platform.release(),
    "os": sh("grep PRETTY_NAME /etc/os-release | cut -d= -f2 | tr -d '\"'"),
    "virtualisation": "cloud VM (Firecracker-style microVM); links are Linux veth pairs, not physical NICs",
    "compiler": sh("gcc --version | head -1"),
    "cflags": re.search(r"CFLAGS\s*\?=\s*(.*)", mk).group(1),
    "openssl": sh("openssl version"),
    "liboqs": re.search(r'OQS_VERSION_TEXT "([^"]+)"', oqs_cfg).group(1),
    "liboqs_commit": sh(f"git -C {root}/third_party/liboqs rev-parse --short HEAD"),
    "liboqs_build": "OQS_DIST_BUILD (runtime CPU dispatch: AVX2 code paths used when available)",
    "libiec61850_commit": sh(f"git -C {root}/third_party/libiec61850 rev-parse --short HEAD"),
    "libiec61850_version": sh(f"grep -m1 'LIB_VERSION_MAJOR\\|VERSION' {root}/third_party/libiec61850/CMakeLists.txt"),
    "clock": "clock_gettime(CLOCK_MONOTONIC), ns resolution",
    "date_utc": sh("date -u +%Y-%m-%dT%H:%M:%SZ"),
}
print(json.dumps(env, indent=2))
