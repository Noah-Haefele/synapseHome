#!/usr/bin/env python3
import argparse
import hashlib
import json
import os


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def build_manifest(stage_dir: str, device_name: str) -> dict:
    # Path from payload/guiDevice or payload/doorDevice : Path on the local machine
    overrides = {
        "synapse-ui.desktop": "$HOME/.local/share/applications/synapse-ui.desktop",
        "icons/48x48/synapse-home.png": "$HOME/.local/share/icons/hicolor/48x48/apps/synapse-home.png",
        "icons/128x128/synapse-home.png": "$HOME/.local/share/icons/hicolor/128x128/apps/synapse-home.png",
        "icons/256x256/synapse-home.png": "$HOME/.local/share/icons/hicolor/256x256/apps/synapse-home.png",
        "icons/512x512/synapse-home.png": "$HOME/.local/share/icons/hicolor/512x512/apps/synapse-home.png",
        "icons/scalable/synapse-home.svg": "$HOME/.local/share/icons/hicolor/scalable/apps/synapse-home.svg",
    }

    if device_name == "guiDevice":
        overrides["gui-synapsed.service"] = "$HOME/.config/systemd/user/gui-synapsed.service"
        overrides["synapse-ui.service"] = "$HOME/.config/systemd/user/synapse-ui.service"
    elif device_name == "doorDevice":
        overrides["door-synapsed.service"] = "$HOME/.config/systemd/user/door-synapsed.service"

    entries = []
    for root, dirs, files in os.walk(stage_dir):
        dirs.sort()
        files.sort()
        for name in files:
            if name == "manifest.json":
                continue
            full = os.path.join(root, name)
            if not os.path.isfile(full) or os.path.islink(full):
                continue

            rel = os.path.relpath(full, stage_dir).replace(os.sep, "/")
            if device_name == "doorDevice" and (rel == "synapse-ui.desktop" or rel.startswith("icons/")):
                continue

            entries.append({
                "source_rel": rel,
                "target": overrides.get(rel, f"/opt/synapseHome/{rel}"),
                "size": os.path.getsize(full),
                "sha256": sha256_file(full),
            })

    build_id_path = os.path.join(stage_dir, ".synapseHome-build-id")
    build_id = ""
    if os.path.isfile(build_id_path):
        with open(build_id_path, "r", encoding="utf-8") as f:
            build_id = f.read().strip()

    return {
        "device": device_name,
        "build_id": build_id,
        "entries": entries,
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--stage-dir", required=True)
    parser.add_argument("--device", required=True, choices=["guiDevice", "doorDevice"])
    parser.add_argument("--output", required=True)
    args = parser.parse_args()

    manifest = build_manifest(args.stage_dir, args.device)
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)


if __name__ == "__main__":
    main()
