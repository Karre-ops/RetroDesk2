#!/bin/bash
# USB-Speicher mit unsinnigen Deskriptoren (Paketgroesse 0, zu gross oder krumm, Deskriptor der Laenge 0, abgeschnitten, Endpunkt 0) an allen
# vier Controllern: abgelehnt oder mit erlaubten Werten benutzt, nie falsche Daten (test/usb/deskr.py, docs/USB.md). Nur QEMU, einer gleichzeitig.
# KERN32=1: USB.K32 am DOS-freien Kern, sonst RDUSB.SYS am FreeDOS-Kern. Aufruf: test/usbdeskr.sh [uhci|ohci|ehci|xhci|xhciss|uhcils][:Fall] ...
cd "$(dirname "$0")/.." || exit 1
T=/tmp/usbdeskr; mkdir -p $T; exec python3 test/usb/deskr.py $T "$@"
