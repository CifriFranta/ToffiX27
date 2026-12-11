# Toffi X27: nahraje obraz souboroveho systemu (<sketch>.fs.uf2 z prekladu) do robota - programator
# "Souborovy system robota (data/)". Robot se pres seriovy port prepne do rezimu nahravani (1200 Bd) a UF2 se zapise
# jako pri nahrani programu (uf2conv.py vedle tohoto skriptu); program ve flash se nemeni, robot se pak restartuje.
#
# Pouziti: python3 upload-fs.py <seriovy port> <obraz .fs.uf2>
import os
import subprocess
import sys

port, uf2 = sys.argv[1], sys.argv[2]
if not os.path.exists(uf2):
    sys.stderr.write("Toffi X27: neni co nahrat - sketch nema slozku data/ (soubory pro souborovy system robota).\n")
    sys.exit(1)

uf2conv = os.path.join(os.path.dirname(os.path.realpath(__file__)), "uf2conv.py")
sys.exit(subprocess.call([sys.executable, "-I", uf2conv, "--serial", port, "--deploy", uf2]))
