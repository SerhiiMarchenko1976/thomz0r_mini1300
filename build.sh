#!/bin/sh
# Compilation du firmware sur macOS. Usage : ./build.sh [clean]
set -e
cd "$(dirname "$0")"
TC="${ARM_TOOLCHAIN:-$(cd .. && pwd)/outils/gcc-arm-none-eabi-10.3-2021.10/bin}"
export PATH="$TC:$PATH"
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc introuvable (définir ARM_TOOLCHAIN)"; exit 1; }
if [ "$1" = "clean" ]; then rm -rf obj bin Makefile.mac; exit 0; fi
python3 mac/genmake.py
sh mac/gen_timestamp.sh
make -f Makefile.mac -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
echo "Firmware : bin/Release/F7Discovery.elf.bin"
