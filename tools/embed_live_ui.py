"""Regenerate the flash-resident controller page after editing liveui.html."""
from pathlib import Path
try:
    root = Path(__file__).resolve().parents[1]
except NameError:  # PlatformIO executes extra scripts without __file__.
    Import("env")
    root = Path(env.subst("$PROJECT_DIR"))
html = (root / 'src/liveui.html').read_text()
html = html.replace('/* PLATFORMER_CONTROLS */', (root / 'games/platformer/web_controls.js').read_text())
assert ')LIVEHTML"' not in html
generated = ('#pragma once\n#include <Arduino.h>\nstatic const char LIVE_UI[] PROGMEM = R"LIVEHTML(' + html + ')LIVEHTML";\n')

output=root / 'src/liveui.h'
if not output.exists() or output.read_text()!=generated:
    output.write_text(generated)

# Games-only settings page: keep the upstream widget UI out of that image.
import gzip
settings = gzip.compress((root / 'src/gamesettings.html').read_bytes(), mtime=0)
settings_header = ('#pragma once\n#include <Arduino.h>\n'
                   'static const uint8_t GAME_SETTINGS_GZ[] PROGMEM = {' +
                   ','.join(str(b) for b in settings) + '};\n'
                   'static const size_t GAME_SETTINGS_GZ_LEN = sizeof(GAME_SETTINGS_GZ);\n')
settings_output = root / 'src/gamesettings.h'
if not settings_output.exists() or settings_output.read_text() != settings_header:
    settings_output.write_text(settings_header)

# Dedicated, family-facing platformer controller; share the tested input module.
controller = (root / 'games/platformer/controller.html').read_text()
controller = controller.replace('/* PLATFORMER_CONTROLLER */', (root / 'games/platformer/controller.js').read_text())
controller = controller.replace('/* PLATFORMER_CONTROLS */', (root / 'games/platformer/web_controls.js').read_text())
controller_gz = gzip.compress(controller.encode(), mtime=0)
controller_header = ('#pragma once\n#include <Arduino.h>\n'
                     'static const uint8_t PLATFORMER_UI_GZ[] PROGMEM = {' +
                     ','.join(str(b) for b in controller_gz) + '};\n'
                     'static const size_t PLATFORMER_UI_GZ_LEN = sizeof(PLATFORMER_UI_GZ);\n')
controller_output = root / 'src/platformerui.h'
if not controller_output.exists() or controller_output.read_text() != controller_header:
    controller_output.write_text(controller_header)
