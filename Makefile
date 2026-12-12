PYTHON ?= python3

.PHONY: format-setup format format-check format-branch format-check-branch

format-setup:
	$(PYTHON) -m venv .venv-format
	.venv-format/bin/python -m pip install -r tools/requirements-format.txt

# Safe defaults: only staged/unstaged changed lines and untracked C/C++ files.
format:
	$(PYTHON) tools/format_cpp.py

format-check:
	$(PYTHON) tools/format_cpp.py --check

# Explicit opt-in to all work on this fork; existing upstream files use hunks.
format-branch:
	$(PYTHON) tools/format_cpp.py --base upstream/main

format-check-branch:
	$(PYTHON) tools/format_cpp.py --check --base upstream/main
