#!/usr/bin/env python3
"""Read-only catalog/lint for NEXTGENONE's flat, single-line skill metadata."""
import argparse
import json
from pathlib import Path
import re


NAME = re.compile(r"[a-z0-9]+(?:-[a-z0-9]+)*")


def scalar(value):
    """Support plain strings, JSON-compatible double quotes and YAML single quotes."""
    if value.startswith('"'):
        value = json.loads(value)
    elif value.startswith("'"):
        if not re.fullmatch(r"'(?:[^']|'')*'", value):
            raise ValueError("invalid single-quoted string")
        value = value[1:-1].replace("''", "'")
    elif (not value or value[0] in "-?:,[]{}#&*!|>@`%"
          or re.search(r":(?:\s|$)|(?:^|\s)#", value)
          or value.lower() in {"null", "true", "false", "~", "yes", "no", "on", "off"}
          or re.fullmatch(r"[+-]?\d+(?:\.\d+)?", value)):
        raise ValueError("expected a basic string; quote punctuation or scalar values")
    if not isinstance(value, str) or not value.strip() or "\n" in value or "\r" in value:
        raise ValueError("expected a nonempty single-line string")
    return value


def metadata(text):
    lines = text.splitlines()
    if not lines or lines[0] != "---":
        raise ValueError("missing opening frontmatter delimiter")
    try:
        end = lines.index("---", 1)
    except ValueError:
        raise ValueError("missing closing frontmatter delimiter") from None
    fields = {}
    for line in lines[1:end]:
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        match = re.fullmatch(r"(name|description):[ \t]*(.*)", line)
        if not match:
            raise ValueError("unsupported metadata; expected flat name/description keys")
        key, value = match.groups()
        if key in fields:
            raise ValueError(f"duplicate {key}")
        try:
            fields[key] = scalar(value.strip())
        except ValueError as exc:
            raise ValueError(f"{key}: {exc}") from None
    if fields.keys() != {"name", "description"}:
        raise ValueError("name and description are required")
    if not NAME.fullmatch(fields["name"]) or len(fields["name"]) > 64:
        raise ValueError("name must be lowercase kebab-case, at most 64 characters")
    if len(fields["description"]) > 1024:
        raise ValueError("description exceeds 1024 characters")
    return fields


def catalog(root):
    skills, errors = [], []
    if not root.is_dir():
        return skills, ["missing .agents/skills directory"]
    for folder in sorted(root.iterdir()):
        if not folder.is_dir() or folder.name.startswith("."):
            continue
        path = folder / "SKILL.md"
        try:
            if folder.is_symlink() or path.is_symlink():
                raise ValueError("symlink not supported; catalog tracks repository files only")
            fields = metadata(path.read_text(encoding="utf-8"))
            if fields["name"] != folder.name:
                raise ValueError(f"name {fields['name']!r} does not match folder")
        except (OSError, ValueError) as exc:
            errors.append(f"{folder.name}/SKILL.md: {exc}")
            continue
        skills.append(fields)
    if not skills and not errors:
        errors.append("no skill directories found")
    return skills, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="machine-readable report")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2] / ".agents" / "skills"
    skills, errors = catalog(root)
    if args.json:
        print(json.dumps({"skills": skills, "errors": errors}, ensure_ascii=False))
    else:
        for skill in skills:
            print(f"{skill['name']}: {skill['description']}")
        for error in errors:
            print(f"ERROR: {error}")
        print(f"{'FAIL' if errors else 'PASS'}: {len(skills)} skills, {len(errors)} errors")
    return int(bool(errors))


if __name__ == "__main__":
    raise SystemExit(main())
