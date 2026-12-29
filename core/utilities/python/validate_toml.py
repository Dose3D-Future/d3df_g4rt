#!/usr/bin/env python3
"""Validate G4RT TOML job configuration files against config.schema.json."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
import tomllib
from typing import Iterable

from jsonschema import Draft7Validator
from referencing import Registry, Resource
from referencing.jsonschema import DRAFT7

from colorama import Fore, Style, init

DEFAULT_SCHEMA_PATH = Path(__file__).resolve().parents[3] / "data" / "schema" / "config.schema.json"


def _build_registry(schema_dir: Path) -> Registry:
    resources: list[tuple[str, Resource]] = []
    for schema_file in schema_dir.rglob("*.json"):
        data = json.loads(schema_file.read_text(encoding="utf-8"))
        resources.append((schema_file.resolve().as_uri(), DRAFT7.create_resource(data)))
    return Registry().with_resources(resources)


def _find_description(error, root_schema: dict, schema_dir: Path) -> str | None:
    if isinstance(error.schema, dict) and error.schema.get("description"):
        return error.schema["description"]

    # Walk schema_path (resolving local and file $ref) to find the nearest enclosing
    # description (e.g. on cross_service.schema.json if/then rules).
    current_root = root_schema
    current = root_schema
    current_dir = schema_dir
    nearest_desc: str | None = current.get("description") if isinstance(current, dict) else None

    for step in error.schema_path:
        while isinstance(current, dict) and "$ref" in current:
            ref = current["$ref"]
            file_part, _, pointer = ref.partition("#")
            if file_part:
                target_file = (current_dir / file_part).resolve()
                current_root = json.loads(target_file.read_text(encoding="utf-8"))
                current = current_root
                current_dir = target_file.parent
            else:
                # Local pointer within the same file
                if not pointer:
                    break
                current = current_root
            if pointer:
                for token in pointer.lstrip("/").split("/"):
                    if not token:
                        continue
                    token = token.replace("~1", "/").replace("~0", "~")
                    if isinstance(current, list) and token.isdigit() and 0 <= int(token) < len(current):
                        current = current[int(token)]
                    elif isinstance(current, dict) and token in current:
                        current = current[token]
                    else:
                        current = None
                        break
                if current is None:
                    break
            if isinstance(current, dict) and current.get("description"):
                nearest_desc = current["description"]

        if isinstance(current, list) and isinstance(step, int) and 0 <= step < len(current):
            current = current[step]
        elif isinstance(current, dict) and step in current:
            current = current[step]
        else:
            break

        if isinstance(current, dict) and current.get("description"):
            nearest_desc = current["description"]

    return nearest_desc


def _format_error(error, root_schema: dict, schema_dir: Path) -> str:
    path_parts = [str(p) for p in error.absolute_path]
    location = ".".join(path_parts) if path_parts else "<root>"
    desc = _find_description(error, root_schema, schema_dir)
    if desc:
        return f"[{location}] {error.message} ({desc})"
    return f"[{location}] {error.message}"


def _collect_deprecated_warnings(data: dict, root_schema: dict) -> list[str]:
    """Collect warnings for any sections or keys present in data that are marked deprecated."""
    warnings: list[str] = []
    props = root_schema.get("properties", {})
    if not isinstance(data, dict) or not isinstance(props, dict):
        return warnings

    for section_name, section_val in sorted(data.items()):
        section_schema = props.get(section_name)
        if not isinstance(section_schema, dict):
            continue
        if section_schema.get("deprecated"):
            desc = section_schema.get("description")
            msg = f"[{section_name}] Deprecated section"
            if desc:
                msg += f" ({desc})"
            warnings.append(msg)
            continue

        if isinstance(section_val, dict):
            sub_props = section_schema.get("properties", {})
            if not isinstance(sub_props, dict):
                continue
            for key in sorted(section_val.keys()):
                key_schema = sub_props.get(key)
                if isinstance(key_schema, dict) and key_schema.get("deprecated"):
                    desc = key_schema.get("description")
                    msg = f"[{section_name}.{key}] Deprecated parameter"
                    if desc:
                        msg += f" ({desc})"
                    warnings.append(msg)

    return warnings


def validate_toml_file_with_warnings(
    toml_path: str | Path, schema_path: str | Path | None = None
) -> tuple[bool, list[str], list[str]]:
    """Validate a single TOML file and return (is_valid, formatted_errors, deprecated_warnings)."""
    toml_file = Path(toml_path)
    schema_file = Path(schema_path).resolve() if schema_path else DEFAULT_SCHEMA_PATH

    if not toml_file.is_file():
        return False, [f"TOML file not found: {toml_file}"], []
    if not schema_file.is_file():
        return False, [f"Schema file not found: {schema_file}"], []

    try:
        with open(toml_file, "rb") as f:
            data = tomllib.load(f)
    except tomllib.TOMLDecodeError as exc:
        return False, [f"TOML syntax error: {exc}"], []

    root_schema = json.loads(schema_file.read_text(encoding="utf-8"))
    base_uri = schema_file.as_uri()
    registry = _build_registry(schema_file.parent).with_resource(
        base_uri, DRAFT7.create_resource(root_schema)
    )
    validator = Draft7Validator({"$ref": base_uri}, registry=registry)

    warnings = _collect_deprecated_warnings(data, root_schema)
    raw_errors = sorted(
        validator.iter_errors(data),
        key=lambda e: ([str(p) for p in e.absolute_path], e.message),
    )
    if not raw_errors:
        return True, [], warnings

    formatted = [_format_error(err, root_schema, schema_file.parent) for err in raw_errors]
    return False, formatted, warnings


def validate_toml_file(toml_path: str | Path, schema_path: str | Path | None = None) -> tuple[bool, list[str]]:
    """Validate a single TOML file and return (is_valid, formatted_errors)."""
    ok, errors, _ = validate_toml_file_with_warnings(toml_path, schema_path)
    return ok, errors


def main(argv: Iterable[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Validate G4RT TOML configuration file(s) against config.schema.json."
    )
    parser.add_argument("toml_files", nargs="+", help="Path(s) to TOML file(s) to validate")
    parser.add_argument(
        "-s",
        "--schema",
        default=str(DEFAULT_SCHEMA_PATH),
        help=f"Path to root JSON schema (default: {DEFAULT_SCHEMA_PATH})",
    )
    args = parser.parse_args(list(argv) if argv is not None else None)

    all_ok = True
    for toml_path in args.toml_files:
        ok, errors, warnings = validate_toml_file_with_warnings(toml_path, args.schema)
        if ok and not warnings:
            print(f"{Fore.GREEN}[OK]{Style.RESET_ALL} {toml_path}", flush=True)
        elif ok and warnings:
            lines = [
                f"{Fore.YELLOW}[WARN]{Style.RESET_ALL} {toml_path} ({len(warnings)} deprecated item(s)):"
            ]
            for idx, warn in enumerate(warnings, start=1):
                lines.append(f"  {idx}. {warn}")
            print("\n".join(lines), file=sys.stderr, flush=True)
        else:
            all_ok = False
            lines = [
                f"{Fore.RED}[ERROR]{Style.RESET_ALL} {toml_path} ({len(errors)} error(s)):"
            ]
            for idx, err in enumerate(errors, start=1):
                lines.append(f"  {idx}. {err}")
            if warnings:
                lines.append(
                    f"{Fore.YELLOW}[WARN]{Style.RESET_ALL} {toml_path} ({len(warnings)} deprecated item(s)):"
                )
                for idx, warn in enumerate(warnings, start=1):
                    lines.append(f"  {idx}. {warn}")
            print("\n".join(lines), file=sys.stderr, flush=True)

    return 0 if all_ok else 1


if __name__ == "__main__":
    init(autoreset=True, strip=False)
    raise SystemExit(main())
