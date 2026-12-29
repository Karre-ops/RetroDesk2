#!/bin/bash
# Punkt 8: RDTCP.MOD mit NE2000 (Crynwr-Paketreiber) in QEMU, Netz "user" (DHCP 10.0.2.15, Host 10.0.2.2).
# Auf dem Host: TCP-Echo 7007, UDP-Echo 7008 (Grossbuchstaben), Verbindung zum Lauscher (Host 12121 -> RD2 2121).
# KARTE=pkt (Vorgabe) wie bisher; isa, pci: Netztreiber NE2000.DRV von RD2 ohne Paketreiber (24.12.2026), falsch: ISA-Karte an anderer
# Adresse, Start muss sauber scheitern. Ohne KARTE laufen alle gleichzeitig. k32: NE2000.K32 auf dem DOS-freien Kern, RDTCP ueber KNETZ.DRV (docs/KERN32.md).
# drv32: NE2000.DRV auf dem DOS-freien Kern; zwei: dazu ist NE2000.K32 geladen und hat die Karte, NE2000.DRV muss die Finger davon lassen (Besitzliste).
cd "$(dirname "$0")/.."
. test/gemein.inc; gezaehlt "$@"
if [ -z "$KARTE" ]; then
  for k in pkt isa pci falsch; do KARTE=$k bash test/netz.sh > obj/netz_$k.log 2>&1 & done; wait
  for k in k32 drv32 zwei; do KARTE=$k bash test/netz.sh > obj/netz_$k.log 2>&1 & done; wait
  for k in pkt isa pci falsch k32 drv32 zwei; do echo "=== $k"; grep -E "^(ok|FEHLER|info)" obj/netz_$k.log; done
  grep -q "^FEHLER" obj/netz_{pkt,isa,pci,falsch,k32,drv32,zwei}.log && exit 1; echo "netz: alles ok"; exit 0
fi
K=$KARTE; case $K in pkt) P=0;; isa) P=100;; pci) P=200;; falsch) P=300;; k32) P=400;; drv32) P=500;; zwei) P=600;; esac; N=NE2000.DRV; RAM=1; [ $K = k32 ] && { N=KNETZ.DRV; RAM=8; export KERN32=1 SHELLZEILE=$'DEVICE=A:\\RD2\\NE2000.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'; FMT=720; export FMT; }
[ $K = drv32 ] && { RAM=8; export KERN32=1 FMT=720; }
[ $K = zwei ] && { RAM=8; export KERN32=1 FMT=720 SHELLZEILE=$'DEVICE=A:\\RD2\\NE2000.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P'; }
IMG=obj/netz_$K.img; SER=obj/netz_${K}_com1.txt; SOCK=/tmp/qmon_netz_$K.sock; HOSTLOG=obj/netz_${K}_host.txt
cat > obj/ae_netz_$K.txt <<'AE'
@echo off
A:\NE2000.COM 0x60 3 0x300
A:\RD2\RD2.EXE /NOMAUS /VGA A:\RD2\NETTEST.EXE PORT
A:\FDAPM.COM POWEROFF
AE
sed -i "s/PORT/$P/" obj/ae_netz_$K.txt; GER=ne2k_isa,iobase=0x300,irq=3; [ $K = pci -o $K = k32 ] && GER=ne2k_pci,addr=5; [ $K = falsch ] && GER=ne2k_isa,iobase=0x340,irq=3
[ $K != pkt ] && sed -i "/NE2000.COM/d" obj/ae_netz_$K.txt
NUR="${NUR:-RD2.EXE RDGDI.MOD RDUSER.MOD RDKX.MOD RDCTL.MOD RDSND.MOD SPEAKER.DRV VGAM.DRV SYS16.FNT SYS8.FNT SYS14.FNT DE.LNG RDTCP.MOD NETTEST.EXE RDTREIB.MOD $N $([ $K = k32 -o $K = zwei ] && echo NE2000.K32)}" bash tools/mkdisk.sh $IMG obj/ae_netz_$K.txt || exit 1
mcopy -o -i $IMG test/qemu/pkt/NE2000.COM ::/
printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nAdapter=%s\r\nEA=0x300\r\n' $N > obj/netz_ini_$K.txt; [ $K != pkt ] && mcopy -o -i $IMG obj/netz_ini_$K.txt ::/RD2/RD2.INI
rm -f $SER $SOCK $HOSTLOG
python3 - $K $P > $HOSTLOG 2>&1 <<'PY' &
import socket, threading, time, sys
K, P = sys.argv[1], int(sys.argv[2])
def tcp_echo():
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', 7007 + P)); s.listen(1)
    c, _ = s.accept(); n = 0
    while True:
        d = c.recv(4096)
        if not d: break
        n += len(d); c.sendall(d)
    print('host: TCP-Echo', n, flush=True); c.close()
def udp_echo():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('127.0.0.1', 7008 + P))
    d, a = s.recvfrom(2000); s.sendto(d.upper(), a); print('host: UDP', d, flush=True)
def lauscher():
    for i in range(240):
        try:
            if 'NETTEST: lauscht' in open('obj/netz_%s_com1.txt' % K, errors='replace').read(): break
        except FileNotFoundError: pass
        time.sleep(0.5)
    time.sleep(1)
    c = socket.create_connection(('127.0.0.1', 12121 + P), timeout=20); c.sendall(b'hallo\r\n')
    d = b''
    try:
        while True:
            x = c.recv(100)
            if not x: break
            d += x
    except Exception as e: print('host: Fehler', e, flush=True)
    print('host: Lauscher Antwort', d, flush=True)
for f in (tcp_echo, udp_echo, lauscher): threading.Thread(target=f, daemon=True).start()
time.sleep(170)
PY
HP=$!
sleep 0.5
timeout 160 qemu-system-i386 -m $RAM -display none -no-reboot -drive file=$IMG,format=raw,if=floppy,index=0 -boot a \
  -netdev user,id=n0,hostfwd=tcp:127.0.0.1:$((12121 + P))-:2121 -device $GER,netdev=n0 -object filter-dump,id=f1,netdev=n0,file=obj/netz_$K.pcap \
  -serial file:$SER -monitor unix:$SOCK,server,nowait >/dev/null 2>&1
kill $HP 2>/dev/null; wait $HP 2>/dev/null
tr -d '\r' < $SER | grep -A1 -E "NETTEST|RDTCP|RD2: (Fehler|SPEICHER|alle)" | grep -v "^--"
cat $HOSTLOG
S=$(tr -d '\r' < $SER)
if [ $K = zwei ]; then
  grep -q "Port 300-31F fuer NE2000.DRV abgelehnt, gehoert NE2000.K32" <<< "$S" && echo "ok     NE2000.DRV bekommt die Karte nicht, das Protokoll nennt beide" || echo "FEHLER doppelt belegt"
  grep -q "RDTCP: Netz bereit" <<< "$S" && echo "FEHLER Netz trotzdem gestartet" || echo "ok     Netz startet nicht"
  grep -q "Speicher vollstaendig zurueck" <<< "$S" && echo "ok     Speicher zurueck" || echo "FEHLER Speicher"; exit 0
fi
if [ $K = falsch ]; then
  grep -q "NETTEST: NetStart 0x00000008" <<< "$S" && echo "ok     keine Karte an der Adresse: RD_ERR_NOTSUP" || echo "FEHLER Start ohne Karte"
  grep -q "Speicher vollstaendig zurueck" <<< "$S" && echo "ok     Speicher zurueck" || echo "FEHLER Speicher"; exit 0
fi
[ $K = pkt ] || { grep -q "$N 0x" <<< "$S" && echo "ok     Netztreiber $N geladen" || echo "FEHLER $N"; }
ok() { grep -q "$2" <<< "$S" && echo "ok     $1" || echo "FEHLER $1"; }
ok "DHCP: Netz bereit" "RDTCP: Netz bereit"
grep -A1 "RDTCP: Netz bereit" <<< "$S" | grep -q "10.0.2.15" && echo "ok     Adresse 10.0.2.15" || echo "FEHLER Adresse"
grep -A1 "NETTEST: Echo Bytes" <<< "$S" | grep -q "00004E20" && grep -A1 "NETTEST: Echo Fehler" <<< "$S" | grep -q "00000000" && echo "ok     TCP-Echo 20000 Bytes fehlerfrei" || echo "FEHLER TCP-Echo"
grep -q "host: UDP b'ping RD2'" $HOSTLOG && grep -A1 "NETTEST: UDP Antwort" <<< "$S" | grep -q "PING RD2" && echo "ok     UDP hin und zurueck" || echo "FEHLER UDP"
grep -q "Lauscher Antwort b'welt" $HOSTLOG && grep -A1 "angenommen, Text" <<< "$S" | grep -q hallo && echo "ok     Lauschen und Annehmen" || echo "FEHLER Lauschen"
grep -A1 "NETTEST: Ende, Fehler" <<< "$S" | grep -q "00000000" && echo "ok     NETTEST ohne Fehler" || echo "FEHLER NETTEST meldet Fehler"
grep -q "Speicher vollstaendig zurueck" <<< "$S" && echo "ok     Speicher zurueck" || echo "FEHLER Speicher"
grep -A1 "NETTEST: Resolve Ergebnis" <<< "$S" | tail -1 | grep -q "00000000" && echo "info   DNS example.com aufgeloest" || echo "info   DNS example.com nicht aufgeloest (Internet?)"
