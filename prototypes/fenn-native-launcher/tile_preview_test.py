"""Exercise the real camera preview with an image/text-only scene already enabled."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import winreg

exe = Path(sys.argv[1]).resolve()
with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Fenn\Virtual Camera", 0,
                    winreg.KEY_READ | winreg.KEY_WOW64_64KEY) as key:
    scene_path = Path(winreg.QueryValueEx(key, "SceneFile")[0])
saved = json.loads(scene_path.read_text(encoding="utf-8-sig"))
assert saved.get("camera_started"), "Enable the virtual camera using an image/text test scene first"
assert all(not item["visible"] or item["type"] in {"image", "text"}
           for item in saved["scenes"][saved["selected_scene"]]["sources"]), "Live capture is excluded from this test"

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    (root / "scenes.json").write_text(json.dumps(saved), encoding="utf-8")
    process = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               text=True, encoding="utf-8", env={**os.environ, "FENN_DATA_DIR": str(root)})
    messages = []
    def read_output():
        for line in process.stdout:
            messages.append(json.loads(line))
    reader = threading.Thread(target=read_output, daemon=True)
    reader.start()
    def send(message):
        process.stdin.write(json.dumps(message) + "\n")
        process.stdin.flush()
    def wait_for(condition, description, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if condition(): return
            if process.poll() is not None: raise AssertionError(f"Controller exited while {description}")
            time.sleep(0.05)
        raise AssertionError(description)
    frame = root / "tile-preview.png"
    try:
        time.sleep(0.2)
        assert not frame.exists(), "A closed tile must not start a preview"
        send({"type": "page_open"})
        wait_for(frame.exists, "Preview did not produce a PNG")
        first = frame.stat().st_mtime_ns
        assert frame.read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
        wait_for(lambda: frame.stat().st_mtime_ns != first, "Preview image did not refresh")
        def has_image(view):
            return view.get("type") == "image" or any(has_image(child) for child in view.get("children", []))
        wait_for(lambda: any(item["type"] == "page" and has_image(item["view"]) for item in messages),
                 "Page did not expose its image component")
        send({"type": "page_close"})
        wait_for(lambda: not frame.exists(), "Closing the page did not clear the preview", timeout=3)
        time.sleep(0.3)
        assert not frame.exists()
        started = time.monotonic()
        send({"type": "shutdown"})
        process.wait(timeout=3)
        reader.join(timeout=1)
        assert process.returncode == 0
        assert not process.stderr.read()
        assert json.loads(scene_path.read_text(encoding="utf-8-sig"))["camera_started"]
        print(f"Passed live PNG refresh, page-close cleanup, closed-page inactivity, and shutdown ({(time.monotonic()-started)*1000:.0f} ms).")
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=3)
