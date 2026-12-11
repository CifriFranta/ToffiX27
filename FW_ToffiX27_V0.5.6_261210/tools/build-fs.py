# Toffi X27: obraz souboroveho systemu ze slozky data/ sketche (vola se pri kazdem prekladu, hacek po objcopy).
# Kdyz ma sketch slozku data/, postavi z ni obraz LittleFS (mklittlefs) a prevede ho na UF2 na adresu souboroveho
# systemu (picotool) - <sketch>.fs.uf2 ve slozce prekladu; nahraje ho programator "Souborovy system robota (data/)".
# Bez slozky data/ jen smaze stary obraz, aby se omylem nenahral.
#
# Pouziti: python3 build-fs.py <slozka sketche> <slozka prekladu> <nazev projektu> <fs_start> <fs_end>
#                              <slozka mklittlefs> <slozka picotool>
import os
import subprocess
import sys

source_dir, build_dir, project, fs_start, fs_end, mklittlefs_dir, picotool_dir = sys.argv[1:8]
fs_start = int(fs_start, 0)
fs_size = int(fs_end, 0) - fs_start
data_dir = os.path.join(source_dir, "data")
image = os.path.join(build_dir, project + ".fs.bin")
uf2 = os.path.join(build_dir, project + ".fs.uf2")

for old in (image, uf2):
    if os.path.exists(old):
        os.remove(old)
if not os.path.isdir(data_dir):
    sys.exit(0)

exe = ".exe" if os.name == "nt" else ""
mklittlefs = os.path.join(mklittlefs_dir, "mklittlefs" + exe)
picotool = os.path.join(picotool_dir, "picotool" + exe)

# Stranka 256 B a blok 4096 B jako LittleFS jadra; velikost presne podle desky (build.fs_start / fs_end).
result = subprocess.run([mklittlefs, "-c", data_dir, "-p", "256", "-b", "4096", "-s", str(fs_size), image],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
if result.returncode != 0:
    sys.stderr.write(result.stdout)
    sys.stderr.write("Toffi X27: obraz souboroveho systemu ze slozky data/ se nepodarilo postavit "
                     "(vejde se do %d kB?).\n" % (fs_size // 1024))
    sys.exit(1)

result = subprocess.run([picotool, "uf2", "convert", image, "-t", "bin", uf2, "-o", "0x%08X" % fs_start, "--family", "data"],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
if result.returncode != 0:
    sys.stderr.write(result.stdout)
    sys.stderr.write("Toffi X27: obraz souboroveho systemu se nepodarilo prevest na UF2.\n")
    sys.exit(1)

print("Toffi X27: obraz souboroveho systemu ze slozky data/ pripraven (%d kB), nahrava se pres Nahrat pomoci programatoru."
      % (fs_size // 1024))
