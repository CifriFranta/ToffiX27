# Kontrola pred prekladem desky Toffi X27: prevzate jadro Philhower musi mit verzi, ze ktere je platform.txt balicku.
# Vyrobeno skriptem tools/make-platform.mjs. Pouziti: python3 check-core.py <build.core.path> <pozadovana verze>
import os
import sys

core_path, required = sys.argv[1], sys.argv[2]
installed = os.path.basename(os.path.dirname(os.path.dirname(os.path.normpath(core_path))))
if installed != required:
    sys.stderr.write("Toffi X27: deska potrebuje jadro Raspberry Pi Pico/RP2040/RP2350 (Earle Philhower) verze %s, "
                     "nainstalovana je %s. Ve spravci desek nainstalujte verzi %s.\n" % (required, installed, required))
    sys.exit(1)
