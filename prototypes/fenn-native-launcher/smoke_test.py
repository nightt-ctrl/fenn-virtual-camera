"""Verify the native launcher using the same JSON lines as the Fenn host."""

import json
import subprocess
import sys
import tomllib
from pathlib import Path


exe = Path(sys.argv[1]).resolve()
manifest = tomllib.loads(Path(__file__).with_name("plugin.toml").read_text(encoding="utf-8"))
assert manifest["mode"] == "live"
assert manifest["run"] == [f"bin/{exe.name}"]
events = [
    {"type": "hello", "protocol": 1, "plugin_id": manifest["id"]},
    {"type": "layout", "target": "tile", "size": "wide"},
    {"type": "event", "id": "other", "kind": "click"},
    {"type": "event", "id": "connect", "kind": "change"},
    {"type": "event", "id": "connect", "kind": "click"},
    {"type": "shutdown"},
    {"type": "event", "id": "connect", "kind": "click"},
]
result = subprocess.run(
    [exe], input="not JSON\n" + "\n".join(map(json.dumps, events)) + "\n",
    text=True, capture_output=True, check=True, timeout=5,
)
messages = [json.loads(line) for line in result.stdout.splitlines()]
assert [message["type"] for message in messages] == ["close_page", "tile", "tile", "log"]
assert messages[1]["view"]["label"] == "Ready"
assert messages[1]["view"]["id"] == "connect"
assert messages[2]["view"] == {"type": "text", "text": "Connected", "size": "title"}
assert not result.stderr, result.stderr
eof = subprocess.run([exe], input="", capture_output=True, text=True, check=True, timeout=5)
eof_messages = [json.loads(line) for line in eof.stdout.splitlines()]
assert [message["type"] for message in eof_messages] == ["close_page", "tile"]
assert eof_messages[1]["view"]["label"] == "Ready"
print("Verified page cleanup, Ready to Connected, ignored unrelated input, shutdown, and EOF.")
