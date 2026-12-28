#!/bin/bash
# Lader RDLADER.SYS: Dateisysteme, Kern ueber 128 KB, kaputte und fehlende Kerne, Startauswahl (test/lader.py). lader.sh [FALL ...]
cd "$(dirname "$0")/.."
exec python3 test/lader.py "$@"
