#!/bin/bash
# RDLOG.COM (docs/PROTOKOLL.md): Protokoll auf der Platte, das einen Haenger und den Reset uebersteht. FreeDOS und RDKERN.SYS je Fall in QEMU:
#  rechnet  Programm in einer Endlosschleife: STAND nach 10 s mit CS:IP im Programm und der letzten Bildschirmzeile
#  zeit     Zeitgeber gesperrt, Programm fragt die Tastatur ab (wie "Taste: neu starten" am Pentium, 29.12.2026): "Der Zeitgeber steht", IRQ0 in der Maske
#  weg      Datei im Betrieb geloescht, ihre Sektoren neu vergeben: RDLOG schreibt nie in die neue Datei
#  voll     mehr als 64 KB Zeilen: Anfang bleibt, das Neueste steht da, Datei gleich lang
# Jeder Lauf endet ohne Herunterfahren (wie Reset). Danach fsck.fat; ein zweiter Start hebt das Protokoll als RDLOG.ALT auf.
cd "$(dirname "$0")/.."; . test/gemein.inc
D=obj/rdlog; export MTOOLS_SKIP_CHECK=1
if [ -z "$FALL" ]; then mkdir -p $D
  for k in fd k32; do for f in rechnet zeit weg voll; do echo $f $k; done; done | xargs -P 4 -L 1 bash -c 'FALL=$0 KERN=$1 bash test/rdlog.sh > obj/rdlog/$0_$1.log 2>&1'
  cat $D/*_*.log; [ $(cat $D/*_*.log | grep -c '^ok') -ge 29 ] && ! grep -q '^FEHLER' $D/*_*.log && echo "rdlog: alles ok" || { echo "rdlog: FEHLER"; exit 1; }; exit 0
fi
N=${FALL}_$KERN; H=$D/$N.img; C="-i $H@@32256"; Q=/tmp/rl_$N.$$; unset KERN32
ok() { if eval "$2"; then echo "ok     $N: $1"; else echo "FEHLER $N: $1"; fi; }
cat > $D/$N.asm <<A
org 100h
%define F_$FALL
  mov ah,9
  mov dx,txt
  int 21h
%ifdef F_rechnet
  sti
h: jmp h
%elifdef F_zeit
  in al,21h
  or al,1
  out 21h,al
h: mov ah,1
  int 16h
  jmp h
%elifdef F_weg
  mov ax,4301h
  xor cx,cx
  mov dx,log
  int 21h
  mov ah,41h
  mov dx,log
  int 21h
  mov ah,3Ch
  xor cx,cx
  mov dx,neu
  int 21h
  mov bx,ax
  mov di,puf
  mov cx,512
  mov al,'N'
  rep stosb
  mov si,400
s: mov ah,40h
  mov cx,512
  mov dx,puf
  int 21h
  dec si
  jnz s
  mov ah,3Eh
  int 21h
  mov ah,0Dh
  int 21h
  call viel
h: jmp h
%else
  call viel
h: jmp h
%endif
viel: mov bp,1500
v1: mov si,zeile
v2: lodsb
  or al,al
  jz v3
  mov bl,al
  mov ax,0DB01h
  int 2Fh
  jmp v2
v3: dec bp
  jnz v1
  mov si,schluss
v4: lodsb
  or al,al
  jz v5
  mov bl,al
  mov ax,0DB01h
  int 2Fh
  jmp v4
v5: ret
txt db 'Probe wartet hier',13,10,'\$'
log db 'C:\\RDLOG.TXT',0
neu db 'C:\\NEU.DAT',0
zeile db 'Zeile aus dem Test mit etwas Text darin, damit es voll wird.',13,10,0
schluss db 'GANZ ZULETZT',13,10,0
puf:
A
nasm -f bin -o $D/$N.com $D/$N.asm || exit 1
bash tools/mkhd.sh $H >/dev/null; dd if=test/daten/mbr_rdfdisk.bin of=$H conv=notrunc 2>/dev/null
[ $KERN = k32 ] && bash tools/kernauf.sh $H@@32256 out/RDKERN.SYS || mcopy -o $C src/disk/fdkern/KERNEL.SYS ::/KERNEL.SYS
python3 - $H test/qemu/boot.img <<'P'
import sys
s = open(sys.argv[2], 'rb').read(512); f = open(sys.argv[1], 'r+b'); f.seek(32256); d = bytearray(f.read(512))
d[0:3] = s[0:3]; d[0x3E:0x200] = s[0x3E:0x200]; d[0x24] = 0x80; f.seek(32256); f.write(d)
P
mcopy $C out/RDLOG.COM ::/; mcopy $C $D/$N.com ::/PROBE.COM; printf 'INSTALL=C:\\RDLOG.COM\r\nSHELL=C:\\PROBE.COM\r\n' > $D/$N.cfg; mcopy -o $C $D/$N.cfg ::/CONFIG.SYS
lauf() { timeout 60 qemu-system-i386 -cpu pentium -m 8 -display none -no-reboot -drive file=$H,format=raw,if=ide -boot c -monitor unix:$Q,server,nowait >/dev/null 2>&1 & sleep $1
  python3 -c "import socket,time; s=socket.socket(socket.AF_UNIX); s.connect('$Q'); s.sendall(b'quit\n'); time.sleep(.5)"; wait; rm -f $Q; }
hol() { rm -f $D/$N.$2; mcopy -n $C ::/$1 $D/$N.$2 2>/dev/null; tr -d '\r' < $D/$N.$2 2>/dev/null | grep -av "^RDLOG frei" > $D/$N.$2.txt; } 2>/dev/null
case $FALL in rechnet) W=18;; zeit) W=30;; *) W=14;; esac; lauf $W; hol RDLOG.TXT txt; T=$D/$N.txt.txt
case $FALL in
rechnet) ok "Kopf" "grep -aq '===== RDLOG' $T"; [ $KERN = k32 ] || ok "Programmstart" "grep -aq 'DOS: Start C:.PROBE.COM' $T && grep -aq 'Programm PROBE.COM' $T"   # RDKERN.SYS startet die Shell selbst, ohne INT 21h
  ok "STAND nach 10 s" "grep -aq 'STAND: 10 s ohne DOS-Aufruf' $T"; ok "letzte Bildschirmzeile" "grep -aq 'BILD: Probe wartet hier' $T";;
zeit) ok "Zeitgeber steht erkannt" "grep -aq 'STAND: Der Zeitgeber steht' $T"; ok "IRQ0 in der Maske" "grep -aqE 'PIC [0-9A-F][13579BDF]/' $T"; ok "letzte Bildschirmzeile" "grep -aq 'BILD: Probe wartet hier' $T";;
weg) hol NEU.DAT neu; ok "neue Datei unversehrt" "python3 -c \"import sys; d=open('$D/$N.neu','rb').read(); sys.exit(0 if len(d)==204800 and d==b'N'*204800 else 1)\""; ok "keine RDLOG.TXT mehr" "! mdir $C ::/RDLOG.TXT >/dev/null 2>&1";;
voll) ok "Laenge bleibt 64 KB" "[ \$(stat -c %s $D/$N.txt) = 65536 ]"; ok "Anfang bleibt" "head -3 $T | grep -aq '===== RDLOG'"; ok "das Neueste steht da, danach die Endemarke" "grep -aA5 'GANZ ZULETZT' $T | grep -aq 'bis hier'";;
esac
python3 -c "d=open('$H','rb').read()[32256:]; open('$D/$N.part','wb').write(d)"; ok "fsck.fat sauber" "fsck.fat -n $D/$N.part >/dev/null 2>&1"; rm -f $D/$N.part
if [ $FALL = rechnet ]; then cp $T $D/$N.erst; lauf 8; hol RDLOG.ALT alt; ok "zweiter Start: voriges Protokoll in RDLOG.ALT" "cmp -s $D/$N.alt.txt $D/$N.erst"
  mdel $C ::/RDLOG.TXT; lauf 8; hol RDLOG.ALT alt; ok "ohne RDLOG.TXT bleibt RDLOG.ALT" "cmp -s $D/$N.alt.txt $D/$N.erst"; fi
