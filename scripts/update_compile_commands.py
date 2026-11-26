import json
import os
import re
import sys

# Leading token of a command: either a quoted path (may contain spaces) or a
# bare path, followed by the rest of the command line.
COMMAND_RE = re.compile(r'\s*("[^"]*"|\S+)(.*)', re.DOTALL)


def main():
    # Resolve project root (parent directory of 'scripts')
    script_dir = os.path.dirname(os.path.abspath(__file__))
    root_dir = os.path.dirname(script_dir)

    src_path = os.path.join(root_dir, "build", "ninja-debug", "compile_commands.json")
    dst_path = os.path.join(root_dir, "compile_commands.json")
    clang_cl = r"C:\Program Files\LLVM\bin\clang-cl.exe"

    # Never fall back to the existing root file: it would keep a stale source
    # list (removed files, missing new ones) and only look up to date.
    if not os.path.exists(src_path):
        print(
            f"Error: Source not found: {src_path}\n"
            "Run 'cmake --preset ninja-debug' and "
            "'cmake --build --preset ninja-debug' first."
        )
        sys.exit(1)

    with open(src_path, "r", encoding="utf-8") as f:
        compile_commands = json.load(f)

    for entry in compile_commands:
        if "command" in entry:
            cmd = entry["command"]

            # 1. Replace MSVC cl.exe with clang-cl.exe. Only the compiler
            # token is checked, so rc.exe entries stay unchanged.
            match = COMMAND_RE.match(cmd)
            if match:
                exe, rest_of_cmd = match.groups()
                if os.path.basename(exe.strip('"')).lower() == "cl.exe":
                    cmd = f'"{clang_cl}"{rest_of_cmd}'

            # 2. Convert MSVC -external:I paths to plain -I
            cmd = re.sub(r"(?<=\s)[-/]external:I", "-I", cmd)

            # 3. Strip -external:W<n> flags
            cmd = re.sub(r"\s[-/]external:W\d\b", "", cmd)

            entry["command"] = cmd

    # Write the patched database to the project root. The trailing newline
    # keeps the end-of-file-fixer pre-commit hook from rewriting the file.
    with open(dst_path, "w", encoding="utf-8") as f:
        json.dump(compile_commands, f, indent=2)
        f.write("\n")

    print(
        f"compile_commands.json updated: {len(compile_commands)} entries "
        "patched for clangd."
    )

    # Slint-generated sources and headers only exist after a build, and clangd
    # cannot resolve the generated includes without them.
    missing = [e["file"] for e in compile_commands if not os.path.exists(e["file"])]
    if missing:
        print(
            f"Warning: {len(missing)} source file(s) in the database do not exist yet "
            "(generated during the build). Run 'cmake --build --preset ninja-debug'."
        )
        for path in missing:
            print(f"  {path}")


if __name__ == "__main__":
    main()
