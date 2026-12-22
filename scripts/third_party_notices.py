#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only
"""Write THIRD-PARTY-NOTICES.txt: the licenses of everything the release package contains.

That is the C++ libraries linked into blinkbreak.exe and, for slint_cpp.dll, Slint with every Rust
crate compiled into it. Run it after a dependency update and commit the result:

    cmake --preset=release
    cmake --build --preset=release
    python scripts/third_party_notices.py

It reads the sources under build/release/_deps and Cargo's local registry, and downloads nothing.
It stops when a license is not on the list of licenses known to be compatible with GPLv3.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
TARGET = "x86_64-pc-windows-msvc"

# Compatible with GPLv3, in the order of preference for a crate that offers a choice.
COMPATIBLE = [
    "GPL-3.0-only", "MIT", "ISC", "BSD-2-Clause", "BSD-3-Clause", "Zlib", "0BSD", "BSL-1.0",
    "Unlicense", "Unicode-3.0", "Apache-2.0", "CC0-1.0",
]  # fmt: skip

# File names that hold the text of a license when a crate has more than one license file.
FILE_HINTS = {
    "MIT": "mit", "Apache-2.0": "apache", "BSD-2-Clause": "bsd", "BSD-3-Clause": "bsd",
    "Zlib": "zlib", "0BSD": "0bsd", "BSL-1.0": "(bsl|boost)", "Unlicense": "unlicense",
    "CC0-1.0": "cc0", "ISC": "isc", "Unicode-3.0": "unicode",
}  # fmt: skip
LICENSE_FILE = re.compile(r"(licen[sc]e|copying|copyright|unlicense)", re.IGNORECASE)


def run(*command: str, cwd: Path) -> str:
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True, encoding="utf-8")
    if result.returncode != 0:
        sys.exit(f"{' '.join(command[:3])} failed:\n{result.stderr}")
    return result.stdout


def choose_licenses(expression: str, name: str) -> list[str]:
    """Returns the licenses to use: all parts of an AND, the preferred one of an OR."""
    chosen = []
    for part in re.split(r"\s+AND\s+", expression.replace("(", "").replace(")", "")):
        options = [option.strip() for option in re.split(r"\s+OR\s+|\s*/\s*", part)]
        usable = [license_id for license_id in COMPATIBLE if license_id in options]
        if not usable:
            sys.exit(f"{name}: '{expression}' is not known to be compatible with GPLv3")
        chosen.append(usable[0])
    return chosen


def read_text(path: Path) -> str:
    lines = path.read_text(encoding="utf-8", errors="replace").lstrip("\ufeff").splitlines()
    return "\n".join(line.rstrip() for line in lines).strip("\n")


def crate_texts(folder: Path, licenses: list[str]) -> list[str]:
    """Returns the license texts a crate ships for the chosen licenses."""
    files = sorted(f for f in folder.iterdir() if f.is_file() and LICENSE_FILE.search(f.name))
    texts = []
    for license_id in licenses:
        named = [f for f in files if re.search(FILE_HINTS[license_id], f.name, re.IGNORECASE)]
        general = [f for f in files if re.fullmatch(r"(?i)(licen[sc]e|copying)(\.\w+)?", f.name)]
        texts += [read_text(f) for f in (named or general or files)]
    # A separate file with the copyright lines belongs to every license.
    texts += [read_text(f) for f in files if re.fullmatch(r"(?i)copyright(\.\w+)?", f.name)]
    return list(dict.fromkeys(texts))


def slint_features(deps: Path) -> str:
    project = deps / "slint-build" / "_cargo-build_slint_cpp.vcxproj"
    found = set(re.findall(r"--features=([\w,-]+)", project.read_text(encoding="utf-8")))
    if len(found) != 1:
        sys.exit(f"Expected one feature list in {project}, found {len(found)}")
    return found.pop()


def rust_components(deps: Path) -> list[dict]:
    slint = deps / "slint-src"
    manifest = str(slint / "api" / "cpp" / "Cargo.toml")
    common = ["--offline", "--locked", "--manifest-path", manifest]
    # Only crates that end up in the DLL: no build scripts, procedural macros or tests.
    tree = run(
        "cargo", "tree", *common, "--no-default-features", "--features", slint_features(deps),
        "--target", TARGET, "-e", "normal,no-proc-macro", "--prefix", "none", "--no-dedupe",
        "-f", "{p}", cwd=slint,
    )  # fmt: skip
    used = {tuple(line.split()[:2]) for line in tree.splitlines() if line.strip()}
    metadata = json.loads(
        run("cargo", "metadata", *common, "--format-version", "1", "--filter-platform", TARGET, cwd=slint)
    )
    packages = {(p["name"], "v" + p["version"]): p for p in metadata["packages"]}

    components = []
    for name, version in sorted(used):
        package = packages[name, version]
        licenses = choose_licenses(package["license"] or "", name)
        texts = [] if licenses == ["GPL-3.0-only"] else crate_texts(Path(package["manifest_path"]).parent, licenses)
        components.append({
            "name": name, "version": version[1:], "licenses": licenses, "texts": texts,
            "url": package["repository"] or f"https://crates.io/crates/{name}",
            "authors": [re.sub(r"\s*<.*?>", "", a) for a in package["authors"]] or [f"The {name} authors"],
        })  # fmt: skip
    fill_missing_texts(components)
    return components


def fill_missing_texts(components: list[dict]) -> None:
    """Adds the standard text for crates that name a license but do not ship its text."""
    def standard_text(license_id: str) -> str:
        return next(c["texts"][0] for c in components if c["licenses"] == [license_id] and c["texts"])

    mit_terms = standard_text("MIT")
    mit_terms = mit_terms[mit_terms.index("Permission is hereby granted"):]
    for component in components:
        if component["texts"] or component["licenses"] == ["GPL-3.0-only"]:
            continue
        for license_id in component["licenses"]:
            if license_id == "MIT":
                holders = ", ".join(component["authors"])
                component["texts"].append(f"MIT License\n\nCopyright (c) {holders}\n\n{mit_terms}")
            else:
                component["texts"].append(standard_text(license_id))


def cpp_components(deps: Path) -> list[dict]:
    def component(name: str, folder: str, license_file: str, url: str, version: str = "") -> dict:
        source = deps / folder
        tag = version or run("git", "describe", "--tags", cwd=source).strip().lstrip("v")
        return {"name": name, "version": tag, "licenses": ["MIT"], "url": url, "texts": [read_text(source / license_file)]}

    fmt_header = (deps / "spdlog-src/include/spdlog/fmt/bundled/base.h").read_text(encoding="utf-8")
    number = int(re.search(r"#define FMT_VERSION (\d+)", fmt_header)[1])
    fmt_version = f"{number // 10000}.{number // 100 % 100}.{number % 100}"
    return [
        component("Glaze", "glaze-src", "LICENSE", "https://github.com/stephenberry/glaze"),
        component("spdlog", "spdlog-src", "LICENSE", "https://github.com/gabime/spdlog"),
        component("fmt (in spdlog)", "spdlog-src", "include/spdlog/fmt/bundled/fmt.license.rst",
                  "https://github.com/fmtlib/fmt", fmt_version),
        component("WinToast", "wintoast-src", "LICENSE.txt", "https://github.com/mohabouje/WinToast"),
    ]  # fmt: skip


def check_texts(components: list[dict]) -> None:
    """Stops when a component under one of the most common licenses comes without its terms."""
    phrases = {"MIT": "Permission is hereby granted", "Apache-2.0": "Apache License"}
    for c in components:
        for license_id in c["licenses"]:
            if license_id != "GPL-3.0-only" and not c["texts"]:
                sys.exit(f"{c['name']}: no license text")
            if license_id in phrases and not any(phrases[license_id] in " ".join(t.split()) for t in c["texts"]):
                sys.exit(f"{c['name']}: the {license_id} text is missing")


def fluent_icons(components: list[dict]) -> dict:
    """The icons of Slint's Fluent widgets, which the Slint compiler puts into blinkbreak.exe."""
    terms = next(c["texts"][0] for c in components if c["licenses"] == ["MIT"])
    terms = terms[terms.index("Permission is hereby granted"):]
    return {
        "name": "Fluent UI System Icons (in Slint)", "version": "", "licenses": ["MIT"],
        "url": "https://github.com/microsoft/fluentui-system-icons",
        "texts": [f"MIT License\n\nCopyright (c) 2020 Microsoft Corporation\n\n{terms}"],
    }  # fmt: skip


def render(components: list[dict]) -> str:
    rule = "=" * 80
    out = [
        "BlinkBreak: third-party software", "",
        "BlinkBreak is licensed under the GNU General Public License, version 3 (see LICENSE). The",
        "release package also contains the software below. Slint, which offers a choice of licenses, is",
        "used under GPL-3.0-only; the others are used under the license named here, which is compatible",
        "with it. Each license text follows once, with the components it applies to.", "",
        "Slint and the i-slint crates are Copyright © SixtyFPS GmbH <info@slint.dev>.", "",
        "Written by scripts/third_party_notices.py. Do not edit.", "", rule, "Components", rule, "",
    ]  # fmt: skip
    by_text: dict[str, tuple[str, list[str]]] = {}
    for c in components:
        label = f"{c['name']} {c['version']}".strip()
        out.append(f"{label}: {' AND '.join(c['licenses'])}, {c['url']}")
        for text in c["texts"]:
            by_text.setdefault(" ".join(text.split()), (text, []))[1].append(label)
    for text, labels in by_text.values():
        out += ["", rule, *wrap(labels), rule, "", text]
    return "\n".join(out) + "\n"


def wrap(labels: list[str]) -> list[str]:
    lines = [""]
    for index, label in enumerate(labels):
        item = label + ("," if index < len(labels) - 1 else "")
        if lines[-1] and len(lines[-1]) + 1 + len(item) > 80:
            lines.append("")
        lines[-1] = f"{lines[-1]} {item}".strip()
    return lines


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--deps", type=Path, default=REPO_ROOT / "build/release/_deps")
    parser.add_argument("--output", type=Path, default=REPO_ROOT / "THIRD-PARTY-NOTICES.txt")
    args = parser.parse_args()

    rust = rust_components(args.deps)
    cpp = cpp_components(args.deps)
    components = [*cpp, fluent_icons(cpp), *rust]
    check_texts(components)
    args.output.write_text(render(components), encoding="utf-8", newline="\n")
    print(f"{args.output.name}: {len(components)} components, {args.output.stat().st_size // 1024} KB")


if __name__ == "__main__":
    main()
