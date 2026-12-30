#!/bin/bash
# Netztreiber fuer 3Com 3C905B (EL90X.DRV, EL90X.K32) gegen ein Registermodell der Karte: kein Emulator bildet sie nach (docs/HARDWARE.md, Netztreiber).
# 32:      EL90X.K32 als Linux-Programm (Open Watcom, -bt=linux), ohne Emulator
# 16:      EL90X.DRV als DOS-Programm in QEMU (hoechstens eines gleichzeitig)
# gegen:   Gegenprobe: absichtlich eingebaute Fehler muessen auffallen, sonst taugt das Modell nichts
# pruef:   NETPRUEF.EXE in QEMU, mit NE2000.DRV und ohne 3Com-Karte
# warm:    Strg+Alt+Entf, waehrend eine Karte den Bus hat: RDTREIB nimmt ihn ihr vor dem Neustart
# kern:    EL90X.K32 am DOS-freien Kern ohne Karte: wird abgelehnt, der Start geht weiter
# Aufruf: test/el90x.sh [32|16|gegen|pruef|warm|kern ...]
cd "$(dirname "$0")/.." || exit 1
export WATCOM=${WATCOM:-/opt/ow}; export PATH=$WATCOM/binl64:$WATCOM/binl:$PATH
F=0; T=obj/el90; S=/tmp/qmon_el90.sock; SER=$T/com1.txt; export QMON=$S; mkdir -p $T
ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
Q() { timeout 10 python3 test/qemu/qmon.py "$@" 2>/dev/null; }
W() { local i; for i in $(seq ${2:-300}); do grep -aq "$1" $SER 2>/dev/null && return 0; kill -0 $QP 2>/dev/null || break; sleep 0.2; done; grep -aq "$1" $SER && return 0; echo "       vergeblich: $1"; return 1; }
bau32() { INCLUDE=$WATCOM/lh wcc386 -q -bt=linux -w3 -fr=$T/p32.err -Isdk -I$1/test/net -fo=$T/p32.o $1/test/net/EL90PROB.C >$T/p32.txt && wlink option quiet system linux name $T/$2 file $T/p32.o || { cat $T/p32.txt; echo "FEHLER $2 nicht uebersetzt"; return 1; }; }
t32() {
  echo "=== EL90X.K32 gegen das Modell"; bau32 . p32 || { F=1; return; }
  timeout 300 $T/p32 > $T/p32.log; grep '^ok\|^FEHLER' $T/p32.log
  ok "K32: alle Faelle" "grep -q '^PROBE-ENDE EL90X.K32: 0 Fehler' $T/p32.log"
}
t16() {
  echo "=== EL90X.DRV gegen das Modell"
  INCLUDE=$WATCOM/h wcc -q -bt=dos -mm -0 -os -s -w3 -fr=$T/p16.err -Isdk -Isrc/drv -Itest/net -fo=$T/p16.obj test/net/EL90PROB.C >$T/p16.txt && wlink option quiet system dos option stack=8192 name $T/EL90P16.EXE file $T/p16.obj || { cat $T/p16.txt; echo "FEHLER nicht uebersetzt"; F=1; return; }
  printf '@echo off\nctty aux\nA:\\EL90P16.EXE\necho ENDE\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
  KERN32= FMT=1440 NUR="RD2.EXE" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null 2>&1; mcopy -o -i $T/a.img $T/EL90P16.EXE ::/ || { echo "FEHLER Diskette"; F=1; return; }
  rm -f $S $SER; touch $SER; timeout 900 qemu-system-i386 -m 8 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1 & QP=$!
  W '^PROBE-ENDE' 4200; Q quit >/dev/null; wait $QP 2>/dev/null; tr -d '\r' < $SER | grep -a '^ok\|^FEHLER'
  ok "DRV: alle Faelle" "grep -aq '^PROBE-ENDE EL90X.DRV: 0 Fehler' $SER"
}
gegen() {   # Name, sed-Ausdruck auf EL90X.H und src/k32/drv/EL90X.C
  echo "=== Gegenprobe: eingebaute Fehler"
  while IFS='~' read -r n x; do
    [ -n "$n" ] || continue
    rm -rf $T/g; mkdir -p $T/g/src/k32 $T/g/test; cp -r src/drv $T/g/src/; cp -r src/k32/drv $T/g/src/k32/; cp -r test/net $T/g/test/
    sed -i "$x" $T/g/src/drv/EL90X.H $T/g/src/k32/drv/EL90X.C; cmp -s src/drv/EL90X.H $T/g/src/drv/EL90X.H && cmp -s src/k32/drv/EL90X.C $T/g/src/k32/drv/EL90X.C && { echo "FEHLER $n: Stelle nicht gefunden"; F=1; continue; }
    bau32 $T/g g32 || { F=1; continue; }
    timeout 300 $T/g32 > $T/g32.log 2>&1
    ok "$n: aufgefallen in Fall $(grep -a '^FEHLER' $T/g32.log | awk '{print $2}' | sort -nu | tr '\n' ' ')" "grep -aq '^FEHLER' $T/g32.log"
  done <<'G'
Bus vor dem Ruecksetzen an~s/& ~4 | 1));/| 5));/
kein UpUnStall nach dem Freigeben~s/^    bef(B_UPAN);  .*/    ;/
MaxPktSize nicht gesetzt~s/a16(4, PUFG);/;/
DmaCtrl ohne upRxEarlyEnable~s/0x00100020UL/0x00100000UL/
Duplex nicht eingestellt~s/voll ? 0x20 : 0/0/
kein RxReset nach MacControl~s/ || !befw(B_RXNEU, 20000)//
TxEnable nach Fehler fehlt~s/noch = 1; } else bef(B_TXAN);/noch = 1; }/
Unterlauf ohne Wiederholung~s/s & 0x10 \&\& !noch/0/
EEPROM ohne Warten~s/for (k = 0; e16(0x0A) & 0x8000; k++) { if (k >= 100) return 0; WARTE(100); }/;/;s/WARTE(170)/;/
Adresse aus den falschen Worten~s/ee\[10 + k\]/ee[k]/g
PHY-Adresse falsch~s/| 24 << 5 |/| 23 << 5 |/
Anschluss nicht umgestellt~s/| 0x00800000UL/| c \& 0x00F00000UL/
Ende laesst den Bus an~s/PSCHR(ort, 4, (WORD)(PLIES(ort, 4) & ~4)); }/; }/
Karte im Schlaf nicht geweckt~s/PLIES(ort, p + 4) & 3/0/
Stromsparregister als Doppelwort~s/r < 0x40 ?/1 ?/
PHY nach TxReset nicht nachgesehen~s/if (++ohne >= 8)/if (0)/
alter Duplexwert bleibt stehen~s/if (!a \&\& !(ml(1) \& 4)) return 0;/if (!a) return 0;/
Sender neu ohne Blick auf die Verbindung~s/else if (verb != 1) { neu++/else { neu++/
G
}
hat() { tr -d '\r' < $SER | grep -aq "$1"; }
pruef() {   # NETPRUEF.EXE: vollstaendiger Lauf mit NE2000 an QEMUs Netz (10.0.2.2), waehrend RDTCP laeuft, EL90X.DRV ohne Karte
  echo "=== NETPRUEF.EXE"
  export INCLUDE=$WATCOM/h; { wcc -0 -mm -zu -os -s -zq -w3 -bt=dos -zl -fr=$T/modl.err -isdk -isrc/drv -itest/net -fo=$T/modl.obj test/net/EL90MODL.C &&
    wlink option quiet format dos name $T/EL90MODL.DRV file obj/rd2mod.obj,$T/modl.obj library out/RD2.LIB,$WATCOM/lib286/dos/clibm.lib option nodefaultlibs,stack=16 disable 1172 &&
    python3 tools/rd2link.py $T/EL90MODL.DRV "3C905B Modell" --type D --flags 0; } >$T/modl.txt 2>&1 || { cat $T/modl.txt; F=1; return; }
  { printf '@echo off\n'; for z in "T NE2000.DRV" "TN NE2000.DRV 10.0.2.3" "T EL90X.DRV" "T EL90MODL.DRV 10.0.2.2"; do printf 'A:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\NETPRUEF.EXE %s\n' "$z"; done; printf 'A:\\FDAPM.COM POWEROFF\n'; } > $T/ae.txt
  KERN32= FMT=1440 NUR="RD2.EXE RDGDI.MOD RDUSER.MOD RDKX.MOD RDCTL.MOD RDCTLX.MOD RDSND.MOD SPEAKER.DRV VGAM.DRV SYS16.FNT SYS8.FNT SYS14.FNT DE.LNG RDTCP.MOD RDTREIB.MOD RDLISTE.MOD NE2000.DRV EL90X.DRV NETPRUEF.EXE" bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null || { F=1; return; }
  printf '[Hardware]\r\nNetz=PAKET\r\n[Netz]\r\nAdapter=NE2000.DRV\r\nEA=0x300\r\n' > $T/ini.txt; mcopy -o -i $T/a.img $T/ini.txt ::/RD2/RD2.INI; mcopy -o -i $T/a.img $T/EL90MODL.DRV ::/RD2/
  rm -f $S $SER; touch $SER; timeout 200 qemu-system-i386 -m 8 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -netdev user,id=n0 -device ne2k_pci,netdev=n0,addr=5 -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1
  tr -d '\r' < $SER | grep -a -A1 '^NETPRUEF' | grep -av '^--\|^NETPRUEF:$' | iconv -f CP437 -t UTF-8 | sed 's/^/       /'
  ok "DHCP-Angebot, ARP und Ping" "hat '^Eigene IP: 10.0.2.15 (DHCP-Angebot von 10.0.2.2)' && hat '^ARP 10.0.2.2: 52:5[45]:' && hat '^Ping 10.0.2.2: 10 von 10'"
  ok "laufendes Netz: angehalten, eigene IP uebernommen, danach wieder da" "hat '^Eigene IP: 10.0.2.15 (laufendes Netz)' && hat '^Ping 10.0.2.3: 10 von 10' && tr -d '\r' < $SER | grep -a -A1 'NETPRUEF: Netz danach' | grep -aq 0x00000000"
  ok "EL90X.DRV ohne Karte: sagt es" "hat '^Keine passende Karte am PCI-Bus'"
  ok "Auskunft des Treibers (Modell statt Karte): Karte, Verbindung, Zaehler, Register" "hat '^  3Com 3C905B-TX, PCI 0:10.0, Port E480h, IRQ 10' && hat '^Verbindung: 100 Mbit, voll duplex' && hat '^Gesendet [1-9][0-9]*, empfangen 0, Fehler 0 / 0, neu eingerichtet 0' && hat 'MacControl 0020'"
  ok "Speicher viermal vollstaendig zurueck" "[ \$(tr -d '\r' < $SER | grep -ac 'Speicher vollstaendig zurueck') = 4 ]"
}
warm() {   # nach pruef: dieselbe Diskette mit EL90MODL.DRV
  echo "=== Strg+Alt+Entf bei laufender Karte"; [ -s $T/EL90MODL.DRV ] || { echo "FEHLER erst pruef"; F=1; return; }
  printf '@echo off\nA:\\RD2\\RD2.EXE /NOMAUS /VGA A:\\RD2\\NETPRUEF.EXE T EL90MODL.DRV\n' > $T/ae.txt; sed 's/$/\r/' $T/ae.txt > $T/ae.bat; mcopy -o -i $T/a.img $T/ae.bat ::/AUTOEXEC.BAT
  rm -f $S $SER; touch $SER; timeout 90 qemu-system-i386 -m 8 -display none -no-reboot -trace pci_cfg_write -D $T/trace.txt -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -netdev user,id=n0 -device ne2k_pci,netdev=n0,addr=5 -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1 & QP=$!
  W '^Verbindung' 250; Q "sendkey ctrl-alt-left"; sleep 1; Q "sendkey ctrl-alt-delete"; sleep 3; kill -0 $QP 2>/dev/null && { echo "       kein Neustart"; Q quit; }; wait $QP 2>/dev/null
  grep 'ne2k.*@0x4 ' $T/trace.txt | sed 's/^/       /' | tail -5
  ok "Strg+Alt+Pfeil: Bus kurz aus und wieder an; Entf: aus vor dem Neustart" "[ \$(grep 'ne2k.*@0x4 ' $T/trace.txt | tail -4 | sed 's/.*<- //' | while read v; do echo -n \$((v >> 2 & 1)); done) = 1010 ] && ! hat '^Fertig'"
}
kern() {
  echo "=== EL90X.K32 am Kern ohne Karte"
  printf '@echo off\nctty aux\necho WEITER\nA:\\FDAPM.COM POWEROFF\n' > $T/ae.txt
  KERN32=1 FMT=1440 NUR="RD2.EXE EL90X.K32" SHELLZEILE=$'DEVICE=A:\\RD2\\EL90X.K32\r\nSHELL=A:\\COMMAND.COM A:\\ /E:512 /P' bash tools/mkdisk.sh $T/a.img $T/ae.txt >/dev/null || { F=1; return; }
  rm -f $S $SER; touch $SER; timeout 90 qemu-system-i386 -m 8 -display none -no-reboot -drive file=$T/a.img,format=raw,if=floppy,index=0 -boot a -netdev user,id=n0 -device ne2k_pci,netdev=n0 -serial file:$SER -monitor unix:$S,server,nowait >$T/qemu.log 2>&1
  tr -d '\r' < $SER | grep -a 'EL90X\|WEITER' | sed 's/^/       /'
  ok "abgelehnt (kein passendes Geraet), Start geht weiter" "hat 'EL90X.K32: kein passendes Geraet' && hat '^WEITER'"
}
for t in ${@:-32 gegen 16 pruef warm kern}; do case $t in 32) t32;; 16) t16;; gegen) gegen;; pruef) pruef;; warm) warm;; kern) kern;; *) echo "unbekannt: $t"; F=1;; esac; done
[ $F = 0 ] && echo "ALLES OK" || echo "ES GAB FEHLER"; exit $F
