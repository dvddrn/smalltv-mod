# C++ formatting for the GeekTV fork

We use LLVM's [clang-format](https://clang.llvm.org/docs/ClangFormat.html), pinned to **23.1.5** in `tools/requirements-format.txt`. The `.clang-format` file defines a readable LLVM-based style: two-space indentation, a 100-column limit, expanded function/if/loop bodies, and preserved include order. This applies to C/C++ source and headers; it is not a request to restyle the upstream project.

## Install once

From `firmware-source`, with Python 3.9+ and Git on macOS/Linux:

```sh
make format-setup
```

This installs the pinned tools into the ignored `.venv-format/` directory. It does not change the PlatformIO environment or require a global LLVM install. Re-run it when the pinned version changes.

## Normal development

```sh
make format        # format pending C/C++ changes
make format-check  # read-only check; exit 1 if formatting is needed
```

The default scope is the staged and unstaged working-copy differences from `HEAD`, plus new untracked C/C++ files. Existing files use LLVM's **git-clang-format** to format changed line ranges. New untracked files are formatted in full. The working copy is updated, but nothing is staged: review `git diff`, then stage the changes you want.

To restrict a run to particular files (paths are relative to your current directory):

```sh
python3 tools/format_cpp.py src/LiveDemo.cpp games/platformer/PlatformerGame.h
python3 tools/format_cpp.py --check src/LiveDemo.cpp
```

If only already-committed work needs checking, the default command has nothing to do. Choose a base explicitly.

## Work already committed on this fork

```sh
make format-branch
make format-check-branch
```

These compare the working copy against its merge base with the local `upstream/main` ref. Files added by the fork are formatted in full; existing upstream files use only the changed line ranges. These commands do not fetch or update the upstream ref. For a different base, including a previous commit or a PR's base SHA:

```sh
python3 tools/format_cpp.py --base HEAD~1
python3 tools/format_cpp.py --check --base <base-ref-or-sha>
```

The `--check` variant is suitable for a scoped CI check. No format-on-save, commit hook or repository-wide formatting job is installed.

## Deliberate whole-file cleanup

Use this only when intentionally cleaning up an entire selected file:

```sh
python3 tools/format_cpp.py --whole-file games/platformer/PlatformerGame.h
python3 tools/format_cpp.py --check --whole-file games/platformer/PlatformerGame.h
```

`--whole-file` requires explicit file paths and cannot be combined with `--base`. It never recursively scans a directory. For legacy upstream code, prefer the normal changed-line command or an editor's format-selection command to avoid unrelated churn. Like any syntax-aware formatter, a changed-line range may expand to nearby syntax needed to format the change correctly; it is not an exact byte-range editor.

## Files that are always excluded

`.clang-format-ignore` is respected by both the wrapper and the official tools. It excludes:

- Generated `src/liveui.h`, `src/gamesettings.h`, `src/platformerui.h` and `src/webui.h`. Edit their HTML sources and regenerate them instead.
- Vendored libraries, reference sources, build output and tool environments.

Symlinks and paths outside this repository are not formatted. Untouched files are not included in changed-line runs. Avoid a manual repository-wide `clang-format -i` invocation.

## Verify the tooling

```sh
python3 tests/formatting/test_format_cpp.py
```

These tests run the real formatter in disposable Git repositories. They cover changed-line scope, committed branch changes, untracked files with spaces in their paths, read-only checks, preserved staging, idempotence, generated/vendor exclusions and outside/symlink rejection. They do not reformat the real repository.
