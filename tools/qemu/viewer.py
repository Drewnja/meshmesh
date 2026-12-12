"""Build and launch the optional, dependency-free macOS AppKit viewer."""
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def default_viewer():
    return 'native' if sys.platform == 'darwin' and shutil.which('swiftc') else 'browser'


def launch(port, title):
    if sys.platform != 'darwin' or not shutil.which('swiftc'):
        raise RuntimeError('Native viewer requires macOS and swiftc; use --viewer browser')
    source = ROOT/'tools/qemu/T5Viewer.swift'
    binary = ROOT/'artifacts/bin/t5viewer'
    if not binary.exists() or binary.stat().st_mtime < source.stat().st_mtime:
        binary.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['swiftc', '-O', str(source), '-o', str(binary)], check=True)
    return subprocess.Popen([str(binary), '--port', str(port), '--title', title])


def close(process):
    if process and process.poll() is None:
        process.terminate()
        try: process.wait(5)
        except subprocess.TimeoutExpired: process.kill(); process.wait()
