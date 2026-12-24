#!/bin/bash
# Lesefehler beim Laden von Modulen (Befund Pentium, 23.12.2026): FreeDOS verschweigt sie bei INT 21h 4B03h, RD2 lief dann in halb geladenen Code
# ("Invalid Opcode"). Jetzt liest der Kern selbst (src/kern/TASK.C bild). Lauf je Modul: mitten im Modul ein kaputter Sektor (test/dos/LESEFEHL.ASM):
# Meldung mit Dateiname, Taste bei weiter kaputter Diskette meldet nochmal, mit lesbarer Diskette laeuft der Start weiter.
cd "$(dirname "$0")/.."; F=0; T=obj/lesef; mkdir -p $T; export MTOOLS_SKIP_CHECK=1
[ -f out/verteilung/2_386_144MB/RD2_386A.IMG ] || bash tools/mkverteil.sh >/dev/null || exit 1
pr() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() {   # $1 Datei  $2 Sektor in der Datei
  I=$T/$1.img; SER=$T/$1.txt; export QMON=/tmp/qmon_lesef.sock; rm -f $QMON; : > $SER; cp out/verteilung/2_386_144MB/RD2_386A.IMG $I
  C=$(mshowfat -i $I ::/RD2/$1 | grep -o '<[0-9]*' | head -1 | tr -d '<')
  L=$(python3 -I -c "import struct,sys; b=open('$I','rb').read(512); u=struct.unpack; r,=u('<H',b[14:16]); f=b[16]; e,=u('<H',b[17:19]); s,=u('<H',b[22:24]); print(r+f*s+e//16+($C-2)*b[13]+$2)")
  nasm -f bin -dTS=$L -dTN=1 -o $T/h.com test/dos/LESEFEHL.ASM || exit 1
  mcopy -o -i $I $T/h.com ::/HOOK.COM; (printf 'INSTALL=A:\\HOOK.COM\r\n'; mtype -i $I ::/CONFIG.SYS) > $T/c.cfg; mcopy -o -i $I $T/c.cfg ::/CONFIG.SYS
  printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nSound=SPEAKER\r\n' > $T/i.ini; mcopy -o -i $I $T/i.ini ::/RD2/RD2.INI
  timeout 150 qemu-system-i386 -cpu pentium -m 16 -display none -no-reboot -drive file=$I,format=raw,if=floppy,index=0 -boot a -serial file:$SER -monitor unix:$QMON,server,nowait >/dev/null 2>&1 & P=$!
  Q() { timeout 10 python3 -I test/qemu/qmon.py "$@" >/dev/null 2>&1; }
  W() { for i in $(seq 90); do [ "$(tr -d '\r' < $SER 2>/dev/null | grep -ac "$1")" -ge $2 ] && return 0; sleep 0.5; done; return 1; }
  pr "$1, Sektor $L: Meldung mit Dateiname" "W 'Lesefehler: .*$1' 1"
  sleep 1; Q "sendkey ret"; pr "$1: weiter kaputt, meldet nochmal" "W 'Lesefehler: .*$1' 2"
  Q "sendkey scroll_lock"; sleep 1; Q "sendkey ret"; pr "$1: wieder lesbar, Schreibtisch kommt" "W 'SHELL: bereit' 1"
  Q quit; wait $P 2>/dev/null; rm -f $I; }
lauf RDKX.MOD 3; lauf RDUSER.MOD 9; lauf RDGDI.MOD 0
[ $F = 0 ] && echo "lesefehler: alles ok"; exit $F
