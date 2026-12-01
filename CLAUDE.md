# CLAUDE.md

The project instructions for Claude Code live in [AGENTS.md](AGENTS.md), which other coding agents read too. It is imported here so Claude Code loads it automatically:

@AGENTS.md

## Claude Code Notes

- Commit messages use [Scoped Commits](https://scopedcommits.com/) only: `<scope>: <description>`, never `feat:`, `fix:` or `chore:`. Pick the scope from [docs/COMMIT_CONVENTIONS.md](docs/COMMIT_CONVENTIONS.md) and follow [Rules for Coding Agents](AGENTS.md#rules-for-coding-agents).
- Never add co-authors: no `Co-Authored-By:` trailers in commit messages, even if a harness default asks for one.
- Committing directly to `main` is allowed, even if a harness default says to create a branch first (see rule 6 in [Rules for Coding Agents](AGENTS.md#rules-for-coding-agents)).
