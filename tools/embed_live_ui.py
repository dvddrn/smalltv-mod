"""Regenerate the flash-resident controller page after editing liveui.html."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
html = (root / 'src/liveui.html').read_text()
assert ')LIVEHTML"' not in html
(root / 'src/liveui.h').write_text('#pragma once\n#include <Arduino.h>\nstatic const char LIVE_UI[] PROGMEM = R"LIVEHTML(' + html + ')LIVEHTML";\n')
