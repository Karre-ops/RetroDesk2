#!/bin/bash
# Tempo von FTP: der Dateimanager laedt und sendet je eine Datei (GR KB, Vorgabe 300) zwischen Festplatte und Host-Server test/ftpserver.py,
# QEMU mit NE2000. Einmal volle CPU, einmal gebremst (-icount shift=10: rund 1 Mio. Befehle je s, etwa zwei- bis dreimal XT).
# Ausgabe KB/s (gemessen am Server) und Zaehler von RDTCP: verworfen = Empfangsring voll, wiederholt = eigene Wiederholungen.
# Nur Vergleichswerte: Platte und Netzkarte sind in QEMU schneller als echte. Aufruf: ftpbench.sh [schnell|langsam]
cd "$(dirname "$0")/.."; F=0; GR=${GR:-300}; W=obj/ftpb; SOCK=/tmp/qmon_ftpb.sock; export QMON=$SOCK
python3 -c "import shutil; shutil.rmtree('$W', True)"; mkdir -p $W/root
python3 -c "
import random; r = random.Random(5)
for n in ('root/LADEN.BIN', 'SENDEN.BIN'): open('$W/' + n, 'wb').write(r.randbytes($GR * 1024))"
printf '[Netz]\r\nDHCP=1\r\n[FTP]\r\nServer=10.0.2.2\r\nPort=2122\r\nBenutzer=retro\r\nKennwort=geheim\r\n' > $W/RD2.INI
cat > $W/ae.txt <<'AE'
@echo off
rem RDTCP.MOD DATFTP.MOD RDKOPIE.MOD (fuer mkdisk)
A:\NE2000.COM 0x60 3 0x300
A:\RD2\RD2.EXE /NOMAUS /CGA A:\RD2\RDDATEI.EXE T C:\T1\
A:\FDAPM.COM POWEROFF
AE
FMT=720 bash tools/mkdisk.sh $W/a.img $W/ae.txt >/dev/null || exit 1
mcopy -o -i $W/a.img test/qemu/pkt/NE2000.COM ::/; mcopy -o -i $W/a.img $W/RD2.INI ::/RD2/RD2.INI
Q() { python3 test/qemu/qmon.py "$@" >/dev/null 2>&1; }
for m in ${1:-schnell langsam}; do
  SER=$W/$m.txt; HOST=$W/$m.host; HD=$W/c.img; rm -f $SER $SOCK; find $W/root -type f ! -name LADEN.BIN -delete
  bash tools/mkhd.sh $HD >/dev/null; mmd -i $HD@@32256 ::/T1; mcopy -i $HD@@32256 $W/SENDEN.BIN ::/T1/
  ZEIT=1 python3 test/ftpserver.py $W/root 2122 > $HOST 2>&1 & HP=$!
  PCAP=; [ -n "$MITSCHNITT" ] && PCAP="-object filter-dump,id=f0,netdev=n0,file=$W/$m.pcap"   # MITSCHNITT=1: Pakete nach obj/ftpb/*.pcap
  B=; P=0.5; [ $m = langsam ] && { B="-icount shift=${BREMSE:-10},sleep=on"; P=2; }
  timeout 250 qemu-system-i386 -m 1 -display none -no-reboot $B -drive file=$W/a.img,format=raw,if=floppy,index=0 -drive file=$HD,format=raw,if=ide,index=0 -boot a \
    -netdev user,id=n0 -device ne2k_isa,iobase=0x300,irq=3,netdev=n0 -serial file:$SER -monitor unix:$SOCK,server,nowait $PCAP >$W/$m.qemu 2>&1 & QP=$!
  waitn() { for i in $(seq 400); do [ "$(grep -c "$1" $SER 2>/dev/null)" -ge "$2" ] 2>/dev/null && return 0; sleep 0.5; kill -0 $QP 2>/dev/null || break; done; echo "FEHLER $m: warte auf $1 ($2)"; F=1; return 1; }
  T() { local k; for k in "$@"; do Q "sendkey $k"; sleep $P; done; }
  waitn "DATEI: bereit" 1 && { sleep 3; T alt-n v; } && waitn "DATEI: Ordner /" 1 && { sleep 3; T l ctrl-c alt-left; } && waitn "DATEI: Ordner C:" 2 && { sleep 2; T ctrl-v; } \
    && waitn "DATEI: Auftrag fertig" 1 && { sleep 5; T s ctrl-c alt-right; } && waitn "DATEI: Ordner /" 2 && { sleep 3; T ctrl-v; } && waitn "DATEI: Auftrag fertig" 2 && { sleep 5; T alt-x; } && waitn "Speicher" 1
  for i in $(seq 60); do kill -0 $QP 2>/dev/null || break; sleep 0.5; done; kill $QP $HP 2>/dev/null; wait $QP $HP 2>/dev/null
  grep ZEIT $HOST | sed "s/host: ZEIT/$m:/"; tr -d '\r' < $SER | grep -E "RDTCP: (empfangen|gesendet|verworfen|wiederholt)" | sed 's/0x//' | while read a b c; do printf '%s %s; ' $b $((16#$c)); done; echo
  mcopy -n -i $HD@@32256 ::/T1/LADEN.BIN $W/geladen_$m.bin 2>/dev/null; cmp -s $W/geladen_$m.bin $W/root/LADEN.BIN && echo "ok     $m: geladene Datei gleich" || { echo "FEHLER $m: geladene Datei weicht ab"; F=1; }
  cmp -s $W/SENDEN.BIN $W/root/SENDEN.BIN && echo "ok     $m: gesendete Datei gleich" || { echo "FEHLER $m: gesendete Datei weicht ab"; F=1; }
done
exit $F
