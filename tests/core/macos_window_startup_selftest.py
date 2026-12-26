"""Run the signed macOS client with a real window and its normal startup screen."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def check_startup(exe, data):
    env = dict(os.environ, PERLIN_DATA_DIR=str(data), PERLIN_NO_UPDATE="1", PERLIN_BOOT_TRACE="1")
    env.pop("PERLIN_PREVIEW", None)
    stderr = data / "console.log"
    log = data / "perlin.log"
    with stderr.open("w") as console:
        client = subprocess.Popen([exe, "--offline", "--accept-eula"], env=env,
                                  stdout=console, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 40
            while time.monotonic() < deadline and client.poll() is None:
                if log.exists():
                    trace = log.read_text(errors="replace")
                    if "[sdl] video driver: cocoa" in trace and "[perf] fps " in trace:
                        print("Cocoa window reached the running frame loop")
                        return True
                time.sleep(0.2)
            print(stderr.read_text(errors="replace")[-4000:], file=sys.stderr)
            return False
        finally:
            if client.poll() is None:
                client.terminate()
                try:
                    client.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    client.kill()
                    client.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="perlin-window-") as directory:
        sys.exit(0 if check_startup(Path(sys.argv[1]).resolve(), Path(directory)) else 1)
