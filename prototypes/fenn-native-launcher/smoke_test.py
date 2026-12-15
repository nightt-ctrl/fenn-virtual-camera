"""Exercise the dashboard protocol using isolated scene files and no real editor."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

exe = Path(sys.argv[1]).resolve()
manifest = tomllib.loads(Path(__file__).with_name("plugin.toml").read_text(encoding="utf-8"))
assert manifest["mode"] == "live"
packaged_name = f"fenn-native-launcher-{manifest['version']}.exe"
assert manifest["run"] == [f"bin/{packaged_name}"]
assert exe.name in {"fenn-native-launcher.exe", packaged_name}
assert manifest["name"] == "Virtual Camera"


def strings(view):
    yield view.get("text", "")
    for child in view.get("children", []):
        yield from strings(child)


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    test_exe = root / exe.name
    shutil.copy2(exe, test_exe)
    scene_file = root / "scenes.json"
    env = {**os.environ, "FENN_DATA_DIR": str(root)}

    def run(events=(), malformed=False):
        result = subprocess.run(
            [test_exe], input=("not JSON\n[]\n" if malformed else "") +
            "".join(json.dumps(event) + "\n" for event in events),
            text=True, encoding="utf-8", capture_output=True, check=True, timeout=5, env=env,
        )
        assert not result.stderr, result.stderr
        return [json.loads(line) for line in result.stdout.splitlines()]

    startup = run()
    assert [item["type"] for item in startup] == ["tile", "page"]
    page = startup[1]
    assert "Scene 1" in list(strings(page["view"]))
    assert any(child.get("id") == "open_editor" and child["primary"] for child in page["view"]["children"])
    assert page["actions"][0]["id"] == "refresh"
    # An ignored click must never launch the editor or claim the camera is connected.
    ignored = run([
        {"type": "tile_click"}, {"type": "event", "id": "other", "kind": "click"},
        {"type": "event", "id": "open_editor", "kind": "change"},
        {"type": "shutdown"}, {"type": "event", "id": "open_editor", "kind": "click"},
    ], malformed=True)
    assert ignored == startup
    for version in range(1, 7):
        scene = {"name": "Desk setup", "selected_source": 0}
        if version == 1:
            scene.update(image_path="private-image-path.png", visible=False)
            expected = "1 source  /  0 visible"
        else:
            scene["sources"] = [{"visible": True}, {"visible": False}, {"visible": True}]
            if version >= 5:
                kinds = ["image", "text", "image"] if version == 5 else ["image", "text", "video"]
                for source, kind in zip(scene["sources"], kinds):
                    source["type"] = kind
            expected = "3 sources  /  2 visible"
        scene_file.write_text(json.dumps({"version": version, "selected_scene": 0, "scenes": [scene]}), encoding="utf-8")
        messages = run([{"type": "page_open"}, {"type": "event", "id": "refresh", "kind": "click"}])
        page_messages = [message for message in messages if message["type"] == "page"]
        assert len(page_messages) == 3  # Initial view, page-open update, then Refresh.
        for message in page_messages:
            content = list(strings(message["view"]))
            assert "Desk setup" in content and expected in content
            if version == 5: assert "2 images  /  1 text source  /  0 live inputs" in content
            if version == 6: assert "1 image  /  1 text source  /  1 live input" in content
            assert "private-image-path" not in json.dumps(message)
    small = run([{"type": "layout", "target": "tile", "size": "small"}])
    assert small[2]["view"]["type"] == "icon"
    # Malformed saved data is read-only and keeps Open Editor available.
    invalid = '{"version":5, broken'
    scene_file.write_text(invalid, encoding="utf-8")
    failed = run()
    assert "Scene details unavailable" in list(strings(failed[1]["view"]))
    assert scene_file.read_text(encoding="utf-8") == invalid
    # No editor executable exists beside this isolated launcher.
    failure = run([{"type": "event", "id": "open_editor", "kind": "click"}])
    assert any(item["type"] == "log" and item["level"] == "error" for item in failure)
    assert "Could not open the editor. Please try again." in list(strings(failure[-1]["view"]))

    # Closed-editor scene switching changes only selection and preserves all content.
    scenes = {"version": 6, "selected_scene": 0, "camera_started": False, "next_scene_number": 3,
              "scenes": [{"name": "First", "sources": [], "selected_source": 0},
                         {"name": "Second", "sources": [], "selected_source": 0}]}
    scene_file.write_text(json.dumps(scenes), encoding="utf-8")
    run([{"type": "event", "id": "scene_select", "kind": "change", "value": {"index": 1, "label": "Second"}}])
    updated = json.loads(scene_file.read_text(encoding="utf-8"))
    assert updated["selected_scene"] == 1
    updated["selected_scene"] = 0
    assert updated == scenes
    unchanged = scene_file.read_bytes()
    run([{"type": "event", "id": "scene_select", "kind": "change", "value": {"index": 99}}])
    assert scene_file.read_bytes() == unchanged
    run([{"type": "page_open"}, {"type": "page_close"}])
    assert not (root / "tile-preview.png").exists()

print("Verified dashboard, source summaries for schemas 1-6, refresh, tile sizes, ignored input, launch failure, invalid-data preservation, shutdown, and EOF.")
