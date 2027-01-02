"""Identify and verify a complete, quiescent Win64 staged tree before local delivery.

Create (on packaging PC):
  python Tools/Playtest/package_manifest.py create "Saved/PlaytestBuilds/build/Archive/Windows" "Saved/PlaytestBuilds/build/tree.json" --launcher NEXTGENONE.exe --commit <full-sha> --configuration Development --engine 5.9.0
Verify (on receiving PC, before launching):
  python Tools/Playtest/package_manifest.py verify "copied Windows" "tree.json"

Copy the whole tree and sidecar privately; do not copy over a running game.
Metadata is supplied by the packaging operator and is not independently attested.
Hash verification checks integrity, not authenticity or UE/Proton compatibility.
Use a fresh offline tree with no active writers; the tool never publishes or launches.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys


STATUS = "PACKAGED_NOT_SMOKE_TESTED"


def plain_stat(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"Link or reparse point is not supported: {path}")
    return info


def safe_existing(path):
    path = Path(os.path.abspath(path))
    for component in (*reversed(path.parents), path):
        plain_stat(component)
    return path


def sidecar_path(root, filename, create):
    path = Path(os.path.abspath(filename))
    safe_existing(path.parent)
    if path == root or root in path.parents:
        raise ValueError("Sidecar must be outside the staged tree")
    if not create:
        if not stat.S_ISREG(safe_existing(path).lstat().st_mode):
            raise ValueError("Sidecar must be a regular file")
    return path


def relative_name(name):
    parts = name.split("/")
    for part in parts:
        if (not part or part in (".", "..") or part.endswith((" ", "."))
                or any(c in '<>:"\\|?*' or ord(c) < 32 for c in part)
                or re.fullmatch(r"(?i)(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])",
                                part.split(".")[0].rstrip(" "))):
            raise ValueError(f"Nonportable path: {name}")
    return PurePosixPath(name).as_posix()


def hash_file(path, before):
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as stream:
        while chunk := stream.read(1024 * 1024):
            digest.update(chunk)
            size += len(chunk)
    after = plain_stat(path)
    if size != before.st_size or (before.st_size, before.st_mtime_ns) != (after.st_size, after.st_mtime_ns):
        raise ValueError(f"File changed while hashing: {path}")
    return {"size": size, "sha256": digest.hexdigest()}


def snapshot(root):
    entries = {}
    seen = set()

    def visit(directory):
        for path in sorted(directory.iterdir()):
            rel = relative_name(path.relative_to(root).as_posix())
            key = rel.casefold()
            if key in seen:
                raise ValueError(f"Case-insensitive path collision: {rel}")
            seen.add(key)
            info = plain_stat(path)
            if stat.S_ISDIR(info.st_mode):
                entries[rel] = {"type": "directory"}
                visit(path)
            elif stat.S_ISREG(info.st_mode):
                entries[rel] = {"type": "file", **hash_file(path, info)}
            else:
                raise ValueError(f"Not a regular file or directory: {path}")

    visit(root)
    return entries


def manifest(entries, launcher, commit, configuration, engine):
    launcher = relative_name(launcher)
    if not launcher.lower().endswith(".exe") or entries.get(launcher, {}).get("type") != "file" or not entries[launcher]["size"]:
        raise ValueError("Launcher must identify a nonempty relative .exe in the tree")
    if not re.fullmatch(r"(?:[0-9a-f]{40}|[0-9a-f]{64})", commit):
        raise ValueError("Expected complete Git commit SHA (lowercase hex)")
    if configuration not in ("Development", "Shipping", "Test", "DebugGame"):
        raise ValueError("Unknown configuration")
    if not re.fullmatch(r"5\.9(?:\.\d+)?", engine):
        raise ValueError("Expected UE 5.9 engine version")
    canonical = json.dumps(entries, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("ascii")
    return {"schema": 1, "status": STATUS, "platform": "Win64", "commit": commit,
            "configuration": configuration, "engine": engine, "launcher": launcher,
            "total_bytes": sum(entry.get("size", 0) for entry in entries.values()),
            "tree_sha256": hashlib.sha256(canonical).hexdigest(),
            "entries": entries}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    for command in ("create", "verify"):
        args = sub.add_parser(command)
        args.add_argument("tree")
        args.add_argument("sidecar")
        if command == "create":
            for key in ("launcher", "commit", "configuration", "engine"):
                args.add_argument("--" + key, required=True)
    args = parser.parse_args()
    try:
        root = safe_existing(args.tree)
        if not root.is_dir() or root == Path(root.anchor):
            raise ValueError("Expected staged directory, not drive root")
        sidecar = sidecar_path(root, args.sidecar, args.command == "create")
        if args.command == "create":
            result = manifest(snapshot(root), args.launcher, args.commit, args.configuration, args.engine)
            with sidecar.open("x", encoding="utf-8") as stream:
                json.dump(result, stream, sort_keys=True, indent=2)
                stream.write("\n")
            print(f"{STATUS}: {result['total_bytes']} bytes, tree {result['tree_sha256']}")
        else:
            with sidecar.open(encoding="utf-8") as stream:
                expected = json.load(stream)
            actual = manifest(snapshot(root), expected["launcher"], expected["commit"],
                              expected["configuration"], expected["engine"])
            if actual != expected:
                missing = sorted(actual["entries"].keys() ^ expected["entries"].keys())
                changed = sorted(k for k in actual["entries"].keys() & expected["entries"].keys()
                                 if actual["entries"][k] != expected["entries"][k])
                raise ValueError(f"Tree verification failed; missing/extra: {missing[:10]}, changed: {changed[:10]}")
            print(f"INTEGRITY_PASS ({STATUS}): {actual['total_bytes']} bytes; launcher {actual['launcher']}")
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
