"""NEXTGENONE local development commands. Run python ng.py --help."""
import argparse
import base64
import ctypes
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import time
from datetime import datetime

sys.dont_write_bytecode = True
from Tools.Testing.ng_editor import Editor

ROOT = Path(__file__).resolve().parent
PROJECT = ROOT / "NEXTGENONE.uproject"
SOLAR = "/Game/Space/L_SolarSystemPrototype"
LOG = ROOT / "Saved/Logs/NEXTGENONE.log"
OUT = ROOT / "Saved/Automation/NG"
PS = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass"]
SUITES = ("all", "runtime", "gas", "inventory", "combat", "network", "multiplayer", "gcfsm", "hfsm", "gravity")


def run(*cmd):
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace",
                          stdin=subprocess.DEVNULL)
    output = (proc.stdout + proc.stderr).rstrip()
    if proc.returncode:
        raise RuntimeError(output[-4000:] or f"{cmd[0]} returned {proc.returncode}")
    return output


def window():
    return int(run(*PS, "-Command", r"""
    $ErrorActionPreference = 'Stop'
    $p = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" |
        Where-Object { $_.CommandLine -like "*$($pwd.Path)\NEXTGENONE.uproject*" })
    if ($p.Count -gt 1) { throw 'Multiple project editors' }
    if ($p.Count) {
        $hwnd = (Get-Process -Id $p[0].ProcessId).MainWindowHandle.ToInt64()
        if (!$hwnd) { throw 'Editor is still starting' }
        $hwnd
    }
    else { 0 }
    """) or 0)


def connect():
    editor = Editor()
    state = editor.inspect()
    if Path(state["project"]).resolve() != PROJECT:
        raise RuntimeError("MCP belongs to another project: " + state["project"])
    return editor, state


def status():
    result = dict(branch=run("git", "branch", "--show-current"), commit=run("git", "rev-parse", "--short", "HEAD"),
                  changes=run("git", "status", "--short").splitlines(), editor_window=window())
    try:
        result["scene"] = connect()[1]
    except (OSError, RuntimeError, ValueError) as exc:
        result["mcp_error"] = str(exc)
    return result


def build():
    if window():
        raise RuntimeError("Close the project editor after saving for a full build, or use ng.py live explicitly.")
    output = run(*PS, "-File", ".agents/skills/ue-build/Verify-Build.ps1")
    if not re.search(r"(?m)^RESULT\s*:\s*PASS\s*$", output):
        raise RuntimeError(output[-3000:])
    return {"build": "PASS", "log": str(ROOT / "Saved/Logs/AgentBuild.log")}


def live():
    if not window() or connect()[1]["pie"]:
        raise RuntimeError("Live Coding requires the project editor outside PIE")
    if run(*PS, "-Command", "@(Get-Process UnrealEditor).Count") != "1":
        raise RuntimeError("Cannot target Live Coding with multiple editors")
    with LOG.open("rb") as stream:
        stream.seek(0, 2)
        run(*PS, "-File", ".agents/skills/ue-build/Trigger-LiveCoding.ps1")
        deadline = time.monotonic() + 180
        while time.monotonic() < deadline:
            for line in stream.readlines():
                if b"LogLiveCoding:" not in line:
                    continue
                message = line.decode(errors="replace").strip()
                if re.search("failed|error:|cancelled", message, re.I):
                    raise RuntimeError(message)
                if re.search("patch complete|patch was successful|no changes detected|already up.to.date", message, re.I):
                    return {"live": message}
            time.sleep(1)
    raise RuntimeError("No confirmed Live Coding result within 180 seconds")


def gravity(state):
    if state["level"] != SOLAR or not state["asteroids"]:
        raise RuntimeError("Expected the solar map and at least one playable asteroid")
    for body in state["asteroids"]:
        if not (body["gravity"] and body["scale"] > 0 and body["falloff"] > 0):
            raise RuntimeError(f"Invalid gravity configuration: {body}")
    return {"check": "gravity configuration", "asteroids": state["asteroids"]}


def report(summary=None):
    if summary is None:
        reports = (OUT.parent / "NEXTGENONE").glob("*/summary.json")
        summary = max(reports, key=lambda p: p.stat().st_mtime, default=None)
        if summary is None:
            raise RuntimeError("No completed automation reports")
    data = json.loads(summary.read_text(encoding="utf-8-sig"))
    keys = ("suite", "passed", "failed", "notRun", "inProcess", "withWarnings", "durationSeconds")
    result = {key: data[key] for key in keys}
    result["summary"] = str(summary)
    result["failures"] = [{"test": t["path"], "errors": t["errors"]} for t in data["tests"]
                          if t["state"] not in ("Success", "SuccessWithWarnings")]
    return result


def test(suite):
    if suite == "gravity":
        return gravity(connect()[1])
    proc = subprocess.run([*PS, "-File", "Tools/Testing/Run-NGAutomation.ps1", "-Suite",
                           "Network" if suite == "multiplayer" else suite],
                          cwd=ROOT, capture_output=True, text=True, errors="replace")
    match = re.search(r"Summary: (.+)", proc.stdout)
    if not match:
        raise RuntimeError((proc.stdout + proc.stderr)[-3000:] or "Missing test summary")
    result = report(Path(match[1].strip()))
    if proc.returncode:
        result["error"] = "Automation failed"
    return result


def screenshot(editor):
    hwnd = window()
    if not hwnd:
        raise RuntimeError("No NEXTGENONE editor window")
    user = ctypes.windll.user32
    minimized = user.IsIconic(hwnd)
    try:
        if minimized:
            user.ShowWindowAsync(hwnd, 4)
            time.sleep(2)
        images = [i for i in editor.call("CaptureEditorImage") if i["type"] == "image"]
        if not images:
            raise RuntimeError("No image returned by Unreal")
        OUT.mkdir(parents=True, exist_ok=True)
        files = []
        for i, image in enumerate(images):
            suffix = {"image/png": "png", "image/jpeg": "jpg"}[image["mimeType"]]
            path = OUT / f"{datetime.now():%Y%m%d-%H%M%S-%f}-{i}.{suffix}"
            path.write_bytes(base64.b64decode(image["data"], validate=True))
            files.append(str(path))
        return {"screenshots": files}
    finally:
        if minimized:
            user.ShowWindowAsync(hwnd, 7)


def alignment(sample):
    position = sample["position"]
    center = min(sample["centers"], key=lambda c: math.dist(c, position))
    radial = [c - p for c, p in zip(center, position)]
    direction = sample["gravity"]
    length = math.hypot(*radial) * math.hypot(*direction)
    if not math.isfinite(length) or length == 0:
        raise RuntimeError("Cannot measure radial gravity at this position")
    return sum(a * b for a, b in zip(radial, direction)) / length


def check_equator(editor, result):
    result["move"] = editor.move_to_equator()
    deadline = time.monotonic() + 25
    grounded_samples = 0
    while time.monotonic() < deadline:
        samples = editor.players()
        result["equator"] = samples
        if len(samples) == 1 and samples[0]["centers"]:
            sample = samples[0]
            sample["radial_cosine"] = alignment(sample)
            sample["target_distance_cm"] = math.dist(result["move"]["target"], sample["position"])
            if (sample["grounded"] and sample["target_distance_cm"] < 6000 and abs(sample["gravity"][2]) < 0.5
                    and sample["radial_cosine"] >= 0.99):
                grounded_samples += 1
                if grounded_samples >= 2:
                    result["equator_screenshots"] = screenshot(editor)["screenshots"]
                    return
            else:
                grounded_samples = 0
        else:
            grounded_samples = 0
        time.sleep(0.3)
    raise RuntimeError("Equator landing with radial gravity not confirmed in PIE")


def solar(editor, state, equator=False):
    if state["pie"] or editor.playing():
        raise RuntimeError("Existing PIE session left running")
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / f"solar-{datetime.now():%Y%m%d-%H%M%S-%f}.json"
    result = {"report": str(path), "level": state["level"], "dirty_maps": state["dirty_maps"],
              "mode": "radial" if equator else "solar"}
    try:
        result["asteroids"] = gravity(state)["asteroids"]
        result["nanite_surfaces"] = [mesh for body in state["asteroids"]
                                     for mesh in body["nanite"] if mesh.startswith("SM_Asteroid_")]
        if not result["nanite_surfaces"]:
            raise RuntimeError("No baked Nanite asteroid surface found")
        editor.call("StartPIE")
        try:
            deadline = time.monotonic() + 30
            while editor.playing():
                samples = editor.players()
                if samples or time.monotonic() >= deadline:
                    break
                time.sleep(0.5)
            else:
                raise RuntimeError("PIE stopped before the player spawned")
            result["players"] = samples
            result.update(screenshot(editor))
            if not samples:
                raise RuntimeError("No playable character in PIE within 30 seconds")
            for sample in samples:
                if not sample["centers"]:
                    raise RuntimeError("No playable asteroid in PIE")
                sample["radial_cosine"] = alignment(sample)
                if not sample["radial_cosine"] >= 0.95:
                    raise RuntimeError("Gravity does not point toward the nearest asteroid")
            if equator:
                if len(samples) != 1:
                    raise RuntimeError("Equator test requires one local player")
                check_equator(editor, result)
        finally:
            if editor.playing():
                editor.call("StopPIE")
            result["pie_stopped"] = not editor.playing()
            if not result["pie_stopped"]:
                raise RuntimeError("PIE is still running")
    except Exception as exc:
        result["error"] = str(exc)
    path.write_text(json.dumps(result, indent=2), encoding="utf-8")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="cmd", required=True)
    for name in ("status", "build", "live", "stop", "screenshot", "logs", "report"):
        commands.add_parser(name)
    commands.add_parser("editor", help="Build and launch via StartEditorFast.cmd if closed")
    commands.add_parser("play").add_argument("map", choices=["solar"], nargs="?", default="solar")
    commands.add_parser("test").add_argument("suite", choices=SUITES, nargs="?", default="all")
    commands.add_parser("verify").add_argument("mode", choices=["fast", "network", "gameplay", "visual", "solar", "radial", "full"],
                                              nargs="?", default="fast")
    args = parser.parse_args()
    if args.cmd == "status":
        return status()
    if args.cmd == "report":
        return report()
    if args.cmd == "editor":
        if not window():
            subprocess.run(["cmd.exe", "/d", "/c", "StartEditorFast.cmd"], cwd=ROOT,
                           stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, check=True)
        return {"editor": "running or starting"}
    if args.cmd == "build":
        return build()
    if args.cmd == "live":
        return live()
    if args.cmd == "logs":
        with LOG.open("rb") as stream:
            stream.seek(max(0, LOG.stat().st_size - 1000000))
            return {"log": str(LOG), "lines": stream.read().decode(errors="replace").splitlines()[-60:]}
    if args.cmd == "test":
        return test(args.suite)
    if args.cmd == "verify":
        if args.mode in ("solar", "radial"):
            return solar(*connect(), equator=args.mode == "radial")
        if args.mode == "visual":
            editor, state = connect()
            return gravity(state) | screenshot(editor)
        if args.mode in ("network", "gameplay"):
            return test("network" if args.mode == "network" else "runtime")
        return build() | test("all" if args.mode == "full" else "runtime")
    editor, state = connect()
    if args.cmd == "screenshot":
        return screenshot(editor)
    if args.cmd == "play":
        if state["level"] != SOLAR or state["pie"]:
            raise RuntimeError("Open the solar level and stop any existing PIE session first")
        editor.call("StartPIE")
    elif state["pie"]:
        editor.call("StopPIE")
    running = editor.inspect()["pie"]
    if running != (args.cmd == "play"):
        raise RuntimeError("PIE did not reach requested state")
    return {"pie": running}


if __name__ == "__main__":
    try:
        result = main()
        print(json.dumps(result, indent=2))
        if "error" in result:
            sys.exit(1)
    except (OSError, RuntimeError, ValueError, KeyError, IndexError, subprocess.SubprocessError) as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        sys.exit(1)
