#!/bin/bash
# Talks to `keytray --mcp` the way Claude does, with a Keytray that has no window and no pad, in a folder of its own.
set -e
cd "$(dirname "$0")/.."
export PATH=$HOME/.local/blood:$PATH
[ -n "$KEYTRAY" ] || { blood build keytray.main -o build/keytray >/dev/null; KEYTRAY=$PWD/build/keytray; }
mkdir -p build; tmp=$(mktemp -d "$PWD/build/mcp.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
python=python3; [ "$OS" != Windows_NT ] || { python=python; KEYTRAY=$(cygpath -m "$KEYTRAY"); tmp=$(cygpath -m "$tmp"); }
PYTHONUTF8=1 $python - "$KEYTRAY" "$tmp" <<'P'
import json, os, subprocess, sys, time
keytray, tmp = sys.argv[1:]
windows = os.name == "nt"
passed = 0

def ok(name, value, detail=""):
    global passed
    if not value: sys.exit(f"FAILED {name}\n{detail}")
    passed += 1

class Home:
    """A Keytray of its own. HOME is relative, because a socket's path can't be long."""
    def __init__(self, name, **prefs):
        self.dir = os.path.join(tmp, name); self.saved = os.path.join(self.dir, "saved"); os.makedirs(self.saved)
        if prefs: json.dump(prefs, open(os.path.join(self.saved, "prefs.json"), "w"))
        self.env = {**os.environ, "HOME": ".", "KEYTRAY_HOME": self.saved, "KEYTRAY_PAD": "off"}
        self.log = open(os.path.join(self.dir, "log"), "w+")
        self.app = None
    def start(self):
        self.app = subprocess.Popen([keytray, "--headless"], cwd=self.dir, env=self.env, stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log)
        sock = os.path.join(self.dir, "Library/Application Support/Keytray/agent.sock")
        for _ in range(100):
            if windows and self.knock(): return self
            if os.path.exists(sock): return self
            time.sleep(.05)
        sys.exit("The app didn't start listening.")
    def knock(self):
        """Whether the app answers. Windows has no file to look for, and a second Keytray only tells the first one to show itself."""
        try: return os.path.exists(os.path.join(self.saved, "agent.lock")) and subprocess.run([keytray, "--headless"], cwd=self.dir, env=self.env, timeout=5).returncode == 0
        except subprocess.TimeoutExpired: return False
    def read(self, name):
        for _ in range(60):
            try: return json.load(open(os.path.join(self.saved, name)))
            except (OSError, ValueError): time.sleep(.05)
        sys.exit(f"{name} wasn't saved")
    def stop(self):
        if self.app: self.app.kill(); self.app.wait()

class Agent:
    def __init__(self, home, name="claude-code"):
        self.p = subprocess.Popen([keytray, "--mcp"], cwd=home.dir, env=home.env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=home.log)
        self.id = 0
        self.hello = self.ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": name, "version": "1"}})
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
    def send(self, m): self.p.stdin.write(json.dumps(m).encode() + b"\n"); self.p.stdin.flush()
    def ask(self, method, params):
        self.id += 1
        self.send({"jsonrpc": "2.0", "id": self.id, "method": method, "params": params})
        while True:
            line = self.p.stdout.readline()
            if not line: sys.exit(f"--mcp stopped answering {method}")
            m = json.loads(line)
            if m.get("id") == self.id: return m
    def call(self, tool, **args):
        m = self.ask("tools/call", {"name": tool, "arguments": args})
        if "error" in m: return False, m["error"]["message"]
        r = m["result"]
        return not r.get("isError", False), r["content"][0]["text"]
    def leave(self): self.p.stdin.close(); return self.p.wait(10)

homes = []
try:
    # Someone who wants to be asked, which is how Keytray comes.
    h = Home("asks").start(); homes.append(h)
    a = Agent(h)
    r = a.hello["result"]
    ok("says who it is", r["serverInfo"]["name"] == "keytray" and "12 keys" in r["instructions"], a.hello)
    tools = {t["name"]: t for t in a.ask("tools/list", {})["result"]["tools"]}
    ok("lists its tools", set(tools) == {"get_pad", "find_actions", "set_keys", "set_layers", "set_profile", "set_lights", "set_caps", "add_keyset", "app_layouts", "check_changes", "undo"}, list(tools))
    ok("nothing resets or flashes the pad", not any(w in json.dumps(list(tools.values())).lower() for w in ("firmware", "bootloader", "factory", "eeprom")))
    ok("reading tools say so", all(tools[t]["annotations"]["readOnlyHint"] for t in ("get_pad", "find_actions", "check_changes")))

    good, text = a.call("get_pad"); pad = json.loads(text)
    ok("reads the pad", good and len(pad["profiles"][0]["layers"]) == 4 and pad["needs_a_yes"] and pad["pad"].startswith("not plugged in"), text)
    good, text = a.call("find_actions", query="auto layout"); found = json.loads(text)["found"]
    ok("finds a shortcut", good and found[0]["name"] == "Auto layout", text)
    good, text = a.call("app_layouts", app="Ink")
    ok("shows an app's layouts", good and "Everyday" in text and "Hard to reach" in text, text)
    key = {"key": 5, **found[0]["set"]}
    good, text = a.call("set_keys", layer=1, note="You use it a lot.", keys=[key, {"key": 99, "shortcut": "cmd+k"}])
    ok("turns a wrong key down, with help", not good and "Use 1 to 12" in text, text)
    ok("and keeps nothing of it", json.loads(a.call("get_pad")[1])["waiting"] == [])
    good, text = a.call("set_keys", layer=1, note="You use it a lot.", keys=[key, {"key": "knob right", "media": "volume up"}])
    ok("suggests", good and text.startswith("2 changes wait"), text)
    pad = json.loads(a.call("get_pad")[1])
    ok("and changes nothing yet", len(pad["waiting"]) == 2 and pad["profiles"][0]["layers"][0]["keys"] == [], pad)
    began = time.time(); good, text = a.call("check_changes", wait_seconds=1)
    ok("waits for a yes", good and text.startswith("Still waiting") and .8 < time.time() - began < 5, text)

    a.send({"jsonrpc": "2.0", "id": "long", "method": "tools/call", "params": {"name": "check_changes", "arguments": {"wait_seconds": 50}}})
    time.sleep(.3); began = time.time()
    ok("stops waiting when it's asked something else", "result" in a.ask("ping", {}) and time.time() - began < 3)
    good, text = a.call("set_lights", note="x" * 1200000, keys={"brightness": 10})
    ok("says when a call is too big", not good and "too much" in text, text)
    a.send({"jsonrpc": "2.0", "id": "deep", "method": "tools/call", "params": {"name": "set_keys", "arguments": {"keys": json.loads("[" * 900 + "]" * 900)}}})
    ok("deep nesting is only an error", not a.call("set_keys", note="", keys=json.loads("[" * 60 + "]" * 60))[0])

    twin = Agent(h)
    good, text = twin.call("set_keys", layer=1, note="", keys=[key])
    ok("nor for another conversation of its own", not good and "Another Claude Code" in text, text)
    ok("which hears nothing about it either", twin.call("check_changes")[1] == "Nothing of yours is waiting.")
    began = time.time(); twin.send({"jsonrpc": "2.0", "id": "last", "method": "tools/call", "params": {"name": "check_changes", "arguments": {"wait_seconds": 50}}})
    ok("leaves in the middle of a wait", twin.leave() == 0 and time.time() - began < 5)

    b = Agent(h, "codex")
    good, text = b.call("set_keys", layer=1, note="", keys=[key])
    ok("one agent at a time", not good and "Claude Code's changes" in text, text)
    good, text = b.call("set_lights", note="", keys={"effect": "Disco"})
    ok("names the effects there are", not good and "Breathing" in text, text)
    ok("leaves when its agent does", b.leave() == 0)
    ok("takes it back", a.call("undo")[1].startswith("Took back"))
    good, text = a.call("erase_pad")
    ok("has no tool it doesn't list", not good, text)
    ok("long and unusual text survives", a.call("set_keys", layer=2, note="é" * 3000, keys=[{"key": 1, "text": "línea 1\nline 2 “quoted”"}])[0])
    a.leave()

    # Someone who doesn't.
    h = Home("trusts", ask_first=False, first_run_done=True).start(); homes.append(h)
    a = Agent(h)
    good, text = a.call("set_keys", layer=1, note="", keys=[key])
    ok("sets a key without asking", good and "It's set in Keytray" in text, text)
    time.sleep(1)
    line = h.read("history.json")["lines"][-1]
    ok("writes its name in History", line["name"] == "Claude", line)
    ok("saves it", h.read("keys.json")["profiles"][0]["layers"][0]["slots"][4]["name"] == "Auto layout")
    good, text = a.call("undo")
    ok("undoes its own", good, text)
    a.leave()

    # The app isn't running, and an agent only says hello.
    h = Home("closed"); homes.append(h)
    a = Agent(h)
    ok("lists tools while Keytray is closed", len(a.ask("tools/list", {})["result"]["tools"]) == 11)
    a.leave()
    ok("and doesn't open it", not os.path.exists(os.path.join(h.saved, "agent.lock") if windows else os.path.join(h.dir, "Library")))
finally:
    for h in homes: h.stop()
print(f"{passed} checks passed")
P
