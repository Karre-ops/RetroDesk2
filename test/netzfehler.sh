#!/bin/bash
# RDTCP gegen eine Gegenstelle auf Rahmenebene, die Pakete verliert, faelscht oder schweigt (test/netzfehler.py, NETFEHL.EXE):
# verlorene Sammelbestaetigung und Fenstermeldung, Platz nach NetClose, Lebenszeichen, RST mit falscher und richtiger Nummer,
# gefaelschte DNS-Antworten, UDP von Fremden, SYN-Flut, DHCP-Miete verlaengern und zuruecknehmen, vergebene Adresse.
# Aufruf: netzfehler.sh [FALL ...]; ALT=Datei: ein anderes RDTCP.MOD (Gegenprobe)
cd "$(dirname "$0")/.."
F=0; T=obj/netzfehler; mkdir -p $T
lauf() {  # $1 Fall  $2 Port
  local I=$T/$1.img L=$T/$1
  printf '@echo off\r\nA:\\NE2000.COM 0x60 3 0x300\r\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\NETFEHL.EXE %s\r\nA:\\FDAPM.COM POWEROFF\r\n' $1 > $L.ae
  NUR="RD2.EXE RDGDI.MOD RDUSER.MOD RDKX.MOD RDCTL.MOD RDSND.MOD SPEAKER.DRV VGAM.DRV SYS16.FNT SYS8.FNT SYS14.FNT DE.LNG RDTCP.MOD NETFEHL.EXE" FMT=1440 bash tools/mkdisk.sh $I $L.ae >/dev/null 2>&1 || { echo "FEHLER $1: mkdisk.sh"; return; }
  [ -n "$ALT" ] && mcopy -o -i $I $ALT ::/RD2/RDTCP.MOD
  mcopy -o -i $I test/qemu/pkt/NE2000.COM ::/
  case $1 in h|n) printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nDHCP=1\r\n';; x) printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nDHCP=1\r\nLease=10.0.2.15 255.255.255.0 10.0.2.2 10.0.2.2 10.0.2.2\r\n';;
    *) printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nDHCP=0\r\nIP=10.0.2.15\r\nMaske=255.255.255.0\r\nGateway=10.0.2.2\r\nDNS=10.0.2.2\r\n';; esac > $L.ini
  mcopy -o -i $I $L.ini ::/RD2/RD2.INI; : > $L.com
  python3 test/netzfehler.py $1 $2 $(($2 + 1)) 170 > $L.log 2>&1 & local P=$!
  timeout 160 qemu-system-i386 -m 2 -display none -no-reboot -drive file=$I,format=raw,if=floppy -boot a -netdev socket,id=n0,udp=127.0.0.1:$(($2 + 1)),localaddr=127.0.0.1:$2 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0 -serial file:$L.com >/dev/null 2>&1
  kill $P 2>/dev/null; tr -d '\r' < $L.com > $L.txt
}
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
FAELLE=${*:-h n a f z v r d u l x}; p=25300
for f in $FAELLE; do while [ "$(jobs -r | wc -l)" -ge ${GLEICH:-4} ]; do sleep 0.3; done; lauf $f $p & p=$((p + 10)); done; wait
for f in $FAELLE; do
  grep -B1 FALSCH $T/$f.txt | sed 's/^/       /'
  case $f in a) w="verlorene Sammelbestaetigung";; f) w="verlorene Fenstermeldung";; z) w="NetClose bei Fenster 0";; v) w="Lebenszeichen, SYN/ACK, falsches RST";; r) w="echtes RST";; d) w="gefaelschte DNS-Antworten";;
    u) w="UDP: Groesse, 8-KB-Puffer, Fremde";; l) w="SYN-Flut am Lauscher";; h) w="DHCP: Miete verlaengert";; n) w="DHCP: Adresse zurueckgenommen";; x) w="DHCP: gemerkte Adresse schon vergeben";; esac
  pr "$w" "grep -q 'NETFEHL: fertig' $T/$f.txt && ! grep -q FALSCH $T/$f.txt"
  [ $f = v ] && pr "  auf alle drei Proben geantwortet oder geschwiegen, wie es sich gehoert" "[ \$(grep -c 'ANTWORT auf Probe [12]' $T/v.log) = 2 ] && ! grep -q 'ANTWORT auf Probe 3' $T/v.log"
  [ $f = l ] && pr "  RST auf ein Paket ohne Verbindung" "grep -q 'RST von RD2 an Port 3998 Nummer 88' $T/l.log"
  [ $f = h ] && pr "  Verlaengern mit der geltenden Adresse als Absender" "grep -q 'DHCP 3 ciaddr 10.0.2.15 Absender 10.0.2.15' $T/h.log"
done
[ $F = 0 ] && echo "netzfehler: alle ok" || echo "netzfehler: FEHLER"
exit $F
