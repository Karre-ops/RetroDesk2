#!/bin/bash
# kernauf.sh ABBILD[@@VERSATZ] KERN: KERN als Startkern in die Wurzel eines Abbilds legen. Ein RD2-Kern kommt als RDKERN.SYS hin und der
# Lader als KERNEL.SYS (docs/KERN32.md), jeder andere (FreeDOS) als KERNEL.SYS.
set -e
if [ "$(head -c 6 "$2" | tail -c 4)" = RD2K ]; then
  L=$(dirname "$2")/RDLADER.SYS; [ -f "$L" ] || L=$(dirname "$0")/../out/RDLADER.SYS   # Kern eines aelteren Standes: Lader dieses Standes
  mcopy -o -i "$1" "$2" ::/RDKERN.SYS; mcopy -o -i "$1" "$L" ::/KERNEL.SYS
else mcopy -o -i "$1" "$2" ::/KERNEL.SYS; for x in RDKERN.SYS FDKERN.SYS; do mdel -i "$1" ::/$x >/dev/null 2>&1 || true; done; fi   # sonst kaeme der RD2-Kern bei der Installation mit
