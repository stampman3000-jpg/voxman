"""Package the SDK builds as catalogue zips and check both architectures."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys

OPEN_MPC_TOOLS = Path(os.environ["OPEN_MPC"]) / "tools"
sys.path.insert(0, str(OPEN_MPC_TOOLS))
from catalog_check import check


def warn_about_doc_versions(repo, slug, version):
    pattern = re.compile(
        rf"(?<![\w-])(?:{re.escape(slug)}-|{re.escape(repo)}/releases/(?:tag|download)/v)"
        r"(\d+\.\d+\.\d+)(?=-mpc\b|[\s/)\]\x60]|$)", re.IGNORECASE,
    )
    for doc in (Path("README.md"), Path("INSTALL.md"), *sorted(Path("docs").rglob("*.md"))):
        if not doc.is_file():
            continue
        for line, text in enumerate(doc.read_text(encoding="utf-8").splitlines(), 1):
            for old_version in sorted(set(pattern.findall(text)) - {version}):
                print(f"::warning file={doc},line={line}::{slug} documentation names {old_version}, current release is {version}")


def package_and_check(project, repo, license_id):
    plugin = json.loads((project / "plugin.json").read_text(encoding="utf-8"))
    name, version = plugin["name"], plugin["version"]
    slug = re.sub(r"[^A-Za-z0-9]+", "-", name).strip("-")
    folder = project / "build" / f"{plugin['manufacturer']} - VST - {name}"
    subprocess.run(
        [sys.executable, str(OPEN_MPC_TOOLS / "sdk_release.py"), str(folder),
         "--version", version, "--id", slug.lower(), "--repo", repo, "--license", license_id, "-o", "dist"],
        check=True,
    )

    for arch, key in (("armv7", "file32"), ("aarch64", "file64")):
        path = Path("dist") / f"{slug}-{version}-mpc-{arch}.zip"
        if not path.is_file():
            raise SystemExit(f"Missing package {path}")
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
        print(f"OK: {path.name}")

    warn_about_doc_versions(repo, slug, version)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--license", required=True)
    parser.add_argument("projects", nargs="+", type=Path)
    args = parser.parse_args()
    for project in args.projects:
        package_and_check(project, args.repo, args.license)
