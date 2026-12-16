#!/usr/bin/env python3
"""Package Voxman & Voxboy SDK 1.2 builds as Open MPC catalogue zips (with unsigned macOS desktop bundles) and verify them."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

OPEN_MPC_TOOLS = Path(os.environ["OPEN_MPC"]) / "tools"
sys.path.insert(0, str(OPEN_MPC_TOOLS))
from catalog_check import check

TARGETS = (("armv7", "file32"), ("aarch64", "file64"))
DESKTOP_KEYS = ("macOS-arm64", "macOS-intel64")
REQUIRED_SKINS = {
    "Plugin Skins/TUI.json",
    "Plugin Skins/Q-Links.json",
    "Plugin Skins/GUI-Popout.json",
}


def warn_about_doc_versions(repo, slug, version):
    pattern = re.compile(
        rf"(?<![\w-])(?:{re.escape(slug)}-|{re.escape(repo)}/releases/(?:tag|download)/v)"
        r"(\d+\.\d+\.\d+)(?=-mpc\b|[\s/)\]\x60]|$)",
        re.IGNORECASE,
    )
    for doc in (Path("README.md"), Path("INSTALL.md"), *sorted(Path("docs").rglob("*.md"))):
        if not doc.is_file():
            continue
        for line, text in enumerate(doc.read_text(encoding="utf-8").splitlines(), 1):
            for old_version in sorted(set(pattern.findall(text)) - {version}):
                print(f"::warning file={doc},line={line}::{slug} documentation names {old_version}, current release is {version}")


def inject_desktop_into_catalog_zip(zip_path, top_dir, folder_name, src_folder, plugin_manifest):
    """Add macOS-arm64/macOS-intel64 bundles and plugin.json keys into the portable folder and update SHA256SUMS."""
    portable_prefix = f"{top_dir}/portable/{folder_name}/"
    plugin_json_member = portable_prefix + "plugin.json"
    sha_member = f"{top_dir}/SHA256SUMS"

    with tempfile.TemporaryDirectory(dir=zip_path.parent) as tmp:
        rebuilt = Path(tmp) / zip_path.name
        with zipfile.ZipFile(zip_path, "r") as zin, zipfile.ZipFile(rebuilt, "w", zipfile.ZIP_DEFLATED) as zout:
            entries_data = {}
            for info in zin.infolist():
                if info.is_dir():
                    continue
                data = zin.read(info.filename)
                if info.filename == plugin_json_member:
                    pj = json.loads(data.decode("utf-8"))
                    for dk in DESKTOP_KEYS:
                        if plugin_manifest.get(dk):
                            pj[dk] = plugin_manifest[dk]
                    data = (json.dumps(pj, indent=2) + "\n").encode("utf-8")
                    zout.writestr(info, data)
                    entries_data[info.filename] = data
                elif info.filename == sha_member:
                    continue
                else:
                    zout.writestr(info, data)
                    entries_data[info.filename] = data

            for dk in DESKTOP_KEYS:
                rel_bundle = plugin_manifest.get(dk)
                if not rel_bundle:
                    continue
                bundle_root = src_folder / rel_bundle
                if not bundle_root.exists():
                    raise ValueError(f"missing desktop bundle for {dk}: {bundle_root}")
                files = [bundle_root] if bundle_root.is_file() else sorted(p for p in bundle_root.rglob("*") if p.is_file())
                for fpath in files:
                    if fpath.is_symlink() or fpath.name == ".DS_Store":
                        raise ValueError(f"invalid desktop file: {fpath}")
                    rel = fpath.relative_to(src_folder).as_posix()
                    member = portable_prefix + rel
                    data = fpath.read_bytes()
                    zi = zipfile.ZipInfo(member)
                    zi.compress_type = zipfile.ZIP_DEFLATED
                    st = fpath.stat()
                    zi.external_attr = (st.st_mode & 0xFFFF) << 16
                    zout.writestr(zi, data)
                    entries_data[member] = data

            sha_lines = []
            prefix = f"{top_dir}/"
            for member in sorted(entries_data):
                if not member.startswith(prefix):
                    continue
                rel = member[len(prefix):]
                digest = hashlib.sha256(entries_data[member]).hexdigest()
                sha_lines.append(f"{digest}  {rel}")
            zout.writestr(sha_member, ("\n".join(sha_lines) + "\n").encode("utf-8"))

        rebuilt.replace(zip_path)


def package_and_check(project, repo, license_id):
    source = json.loads((project / "plugin.json").read_text(encoding="utf-8"))
    name, version = source["name"], source["version"]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise SystemExit(f"plugin.json version must be strict X.Y.Z, got {version!r}")
    slug = re.sub(r"[^A-Za-z0-9]+", "-", name).strip("-")
    folder = project / "build" / f"{source['manufacturer']} - VST - {name}"
    plugin = json.loads((folder / "plugin.json").read_text(encoding="utf-8"))

    for key in ("file32", "file64", *DESKTOP_KEYS):
        if not plugin.get(key):
            raise SystemExit(f"{name}: built plugin.json missing {key}")

    entries = json.loads((project / "presets/presets.json").read_text(encoding="utf-8"))["presets"]
    expected_xpls = {f"Presets/{e['number']:03d}-{e['folder']}-{e['name']}.xpl" for e in entries}
    actual_xpls = {f.relative_to(folder).as_posix() for f in (folder / "Presets").rglob("*") if f.is_file()}
    if not entries or actual_xpls != expected_xpls:
        raise SystemExit(f"{name}: expected {len(expected_xpls)} Factory XPLs, got {len(actual_xpls)}")

    art = {f.relative_to(folder).as_posix() for f in (folder / "Plugin Skins").rglob("*") if f.is_file()}
    missing = REQUIRED_SKINS - art
    if missing:
        raise SystemExit(f"{name}: missing required skin files: {sorted(missing)}")
    if "Plugin Skins/GUI-ProgramEdit.json" in art:
        raise SystemExit(f"{name}: effect should not ship GUI-ProgramEdit.json")
    if any(p.startswith("Plugin Skins/browser_images/") for p in art):
        raise SystemExit(f"{name}: effect should not ship browser_images/")

    dist = Path("dist")
    dist.mkdir(exist_ok=True)
    top_dir = f"{slug}-{version}"

    # Stage standalone-only copy for sdk_release.py so it produces the Open MPC installer layout
    with tempfile.TemporaryDirectory(dir=dist) as tmp:
        stage = Path(tmp) / folder.name
        for rel in sorted(art | actual_xpls | {"version.xml", plugin["file32"], plugin["file64"]}):
            dst = stage / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(folder / rel, dst)
        standalone_pj = {k: v for k, v in plugin.items() if k not in DESKTOP_KEYS}
        (stage / "plugin.json").write_text(json.dumps(standalone_pj, indent=2) + "\n", encoding="utf-8")

        subprocess.run(
            [sys.executable, str(OPEN_MPC_TOOLS / "sdk_release.py"), str(stage),
             "--version", version, "--id", slug.lower(), "--repo", repo, "--license", license_id, "-o", "dist"],
            check=True,
        )

    for arch, key in TARGETS:
        path = dist / f"{slug}-{version}-mpc-{arch}.zip"
        if not path.is_file():
            raise SystemExit(f"Missing package {path}")
        inject_desktop_into_catalog_zip(path, top_dir, folder.name, folder, plugin)

        errors, warnings, release = check(
            path, catalog=True, expect_id=slug.lower(), expect_repo=repo, require_portable=True,
        )
        for warning in warnings:
            print(f"{path.name}: warning: {warning}")
        if errors:
            raise SystemExit(f"{path.name}: " + "\n".join(errors))

        manifest = release["manifest"]
        expected = ("portable", version, arch, plugin[key])
        if (manifest["layout"], manifest["version"], manifest["arch"], manifest["so"]) != expected:
            raise SystemExit(f"{path.name}: expected a portable {arch} package at version {version} with {plugin[key]}")

        with zipfile.ZipFile(path) as zf:
            names = [e.filename for e in zf.infolist() if not e.is_dir()]
            if not all(n.startswith(f"{top_dir}/") for n in names):
                raise SystemExit(f"{path.name}: top-level folder is not {top_dir}/")
            for req in (f"{top_dir}/install.sh", f"{top_dir}/uninstall.sh", f"{top_dir}/INSTALL.md",
                        f"{top_dir}/SHA256SUMS", f"{top_dir}/mpc-plugin.json"):
                if req not in names:
                    raise SystemExit(f"{path.name}: missing {req}")
            if any(stat.S_ISLNK(e.external_attr >> 16) for e in zf.infolist()):
                raise SystemExit(f"{path.name}: symlink in archive")
            portable_prefix = f"{top_dir}/portable/{folder.name}/"
            pj = json.loads(zf.read(portable_prefix + "plugin.json"))
            for dk in (key, *DESKTOP_KEYS):
                if pj.get(dk) != plugin[dk]:
                    raise SystemExit(f"{path.name}: shipped plugin.json missing/mismatched {dk}")
            if zf.read(portable_prefix + plugin[key]) != (folder / plugin[key]).read_bytes():
                raise SystemExit(f"{path.name}: ARM library {plugin[key]} differs from build")
            if zf.testzip() is not None:
                raise SystemExit(f"{path.name}: corrupt ZIP member")
        print(f"OK: {path.name} (Open MPC portable layout + {key} + macOS-arm64 + macOS-intel64 + {len(expected_xpls)} XPLs)")

    warn_about_doc_versions(repo, slug, version)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--license", required=True)
    parser.add_argument("projects", nargs="+", type=Path)
    args = parser.parse_args()
    for project in args.projects:
        package_and_check(project, args.repo, args.license)
