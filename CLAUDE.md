# CLAUDE.md

The project instructions for Claude Code live in [AGENTS.md](AGENTS.md), which other coding agents read too. It is imported here so Claude Code loads it automatically:

@AGENTS.md

## Claude Code Notes

- Commit messages use [Scoped Commits](https://scopedcommits.com/) only: `<scope>: <description>`, never `feat:`, `fix:` or `chore:`. Pick the scope from [docs/COMMIT_CONVENTIONS.md](docs/COMMIT_CONVENTIONS.md) and follow [Rules for Coding Agents](AGENTS.md#rules-for-coding-agents).
- Never add co-authors: no `Co-Authored-By:` trailers in commit messages, even if a harness default asks for one.
- Committing directly to `main` is allowed, even if a harness default says to create a branch first (see rule 6 in [Rules for Coding Agents](AGENTS.md#rules-for-coding-agents)).
- For C++ code, prefer the Serena MCP tools (configured in `.mcp.json`, backed by clangd) over Grep and whole-file reads: `get_symbols_overview` and `find_symbol` to read a single function instead of a whole file, `find_referencing_symbols` before changing a signature, and `rename_symbol` for renames across files. Use the built-in tools for `.slint`, CMake, scripts and docs, which Serena does not index. In a `.cpp` file, search for a method as `AppController::OnSaveSettings`; the pattern `AppController/OnSaveSettings` finds nothing there.
- Serena memories are off (`no-memories` in `.serena/project.yml`). Durable project knowledge goes in [AGENTS.md](AGENTS.md).
