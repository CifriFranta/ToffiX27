# Toffi X27: prelozeny program do slozky build/ sketche (vola se pri kazdem prekladu, hacek po objcopy, od 0.5.6).
# Zkopiruje <projekt>.bin ze slozky prekladu jako build/<sketch>.bin a vedle nej zabaleny build/<sketch>.bin.gz
# (gzip -9; zavadec jadra ho rozbali sam). Oba jdou nahrat do robota pres Wi-Fi na strance Soubory -> Nahrat program.
#
# Pouziti: python3 export-bin.py <slozka sketche> <slozka prekladu> <nazev projektu>
import gzip
import os
import shutil
import sys

source_dir, build_dir, project = sys.argv[1:4]
program = os.path.join(build_dir, project + ".bin")
if not os.path.isfile(program):
    sys.stderr.write("Toffi X27: prelozeny program %s nenalezen - do build/ se nekopiruje.\n" % program)
    sys.exit(0)

sketch = os.path.basename(os.path.normpath(source_dir))
export_dir = os.path.join(source_dir, "build")
os.makedirs(export_dir, exist_ok=True)
target = os.path.join(export_dir, sketch + ".bin")
shutil.copyfile(program, target)

# mtime=0: stejny program = stejny soubor .gz
with open(program, "rb") as raw:
    data = raw.read()
with open(target + ".gz", "wb") as packed:
    with gzip.GzipFile(filename=sketch + ".bin", mode="wb", compresslevel=9, fileobj=packed, mtime=0) as stream:
        stream.write(data)

print("Toffi X27: program pro nahrani pres Wi-Fi: %s (%d kB), %s.gz (%d kB)" %
      (target, len(data) // 1024, target, os.path.getsize(target + ".gz") // 1024))
