"""用本机 C++17 编译器运行无需开发板的回归测试。"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ["src/level_meter.cpp", "src/screen.cpp", "src/wave.cpp", "src/commands.cpp"]


def test(sanitize):
    flags = ["-std=c++17", "-Isrc", "-Wall", "-Wextra", "-Werror", "-pedantic"]
    if sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-fno-omit-frame-pointer"]
    tests = sorted((ROOT / "test").glob("*_test.cpp"))
    if not tests:
        raise SystemExit("No tests found")
    with tempfile.TemporaryDirectory() as tmp:
        for source in tests:
            exe = Path(tmp) / source.stem
            subprocess.run([os.environ.get("CXX", "c++"), *flags, source, *SOURCES,
                            "-o", exe], cwd=ROOT, check=True)
            subprocess.run([exe], check=True)
            print(f"PASS  {source.stem}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    test(parser.parse_args().sanitize)
