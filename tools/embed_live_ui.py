"""Regenerate the flash-resident controller page after editing liveui.html."""
from pathlib import Path
try:
    root = Path(__file__).resolve().parents[1]
except NameError:  # PlatformIO executes extra scripts without __file__.
    Import("env")
    root = Path(env.subst("$PROJECT_DIR"))
html = (root / 'src/liveui.html').read_text()
assert ')LIVEHTML"' not in html
generated = ('#pragma once\n#include <Arduino.h>\nstatic const char LIVE_UI[] PROGMEM = R"LIVEHTML(' + html + ')LIVEHTML";\n')

output=root / 'src/liveui.h'
if not output.exists() or output.read_text()!=generated:
    output.write_text(generated)
