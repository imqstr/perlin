"""Run Perlin's captured pointer handler with simulated Android events."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
javac, java = shutil.which("javac"), shutil.which("java")
if not javac or not java:
    print("JDK unavailable; Android mouse JVM test skipped")
    sys.exit(77)
sources = sorted((root / "tests/core/android_mouse").glob("*.java"))
sources.append(root / "platforms/android/app/src/main/java/io/perlin/client/CapturedMouse.java")
with tempfile.TemporaryDirectory() as output:
    subprocess.run([javac, "-d", output, *sources], check=True)
    subprocess.run([java, "-cp", output, "io.perlin.client.CapturedMouseSelfTest"], check=True)
