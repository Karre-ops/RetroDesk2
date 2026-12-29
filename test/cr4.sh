#!/bin/bash
# DOS-freier Kern und CR4/RDTSC.
#  1. Ein Erweiterungs-ROM laesst in CR4 VME, PVI, TSD und DE stehen (0Fh): der Kern raeumt es weg.
#  2. RDTSC loest im V86-Modus eine Ausnahme aus, wie am Pentium MMX (ASUS SP97-V, Award 4.51PG, 29.12.2026): der Kern fuehrt es selbst aus.
#     Emulatoren tun das nicht von sich aus. Darum setzt test/k32/tsd.py im laufenden Programm CR4.TSD ueber die gdb-Schnittstelle von QEMU.
# KERN=Datei nimmt einen anderen RDKERN.SYS (Gegenprobe).
cd "$(dirname "$0")/.."
K=${KERN:-out/RDKERN.SYS}; D=obj/cr4${KERN:+_alt}; mkdir -p $D; F=0
cat > $D/rom.asm <<'A'
        org 0
        db 55h, 0AAh, 1                 ; Erweiterungs-ROM, 512 Bytes
        cpu 586
        push eax
        mov  eax, 0Fh
        mov  cr4, eax
        pop  eax
        retf
        times 511-($-$$) db 0
        db 0                            ; Pruefsumme
A
nasm -f bin -o $D/rom.bin $D/rom.asm && python3 -c "
d = bytearray(open('$D/rom.bin', 'rb').read()); d[511] = -sum(d[:511]) & 255; open('$D/rom.bin', 'wb').write(d)" || exit 1
cat > $D/tsc.asm <<'A'
        org 100h
        cpu 586
        rdtsc
        mov  ebx, eax
        rdtsc
        cmp  eax, ebx
        mov  dx, gut
        jne  .a
        mov  dx, steht
.a:     mov  ah, 9
        int  21h
        mov  ax, 4C00h
        int  21h
gut:    db "TSC-LAEUFT",13,10,"$"
steht:  db "TSC-STEHT",13,10,"$"
A
nasm -f bin -o $D/TSC.COM $D/tsc.asm || exit 1
printf '@echo off\r\nA:\\TSC.COM > A:\\TSC.TXT\r\nECHO ENDE > A:\\ENDE.TXT\r\nA:\\FDAPM.COM POWEROFF\r\n' > $D/ae.txt
KERN32=1 FMT=1440 SHELLZEILE='SHELL=A:\COMMAND.COM A:\ /E:512 /P' bash tools/mkdisk.sh $D/a.img $D/ae.txt >/dev/null || { echo "FEHLER mkdisk"; exit 1; }
bash tools/kernauf.sh $D/a.img $K || exit 1; mcopy -o -i $D/a.img $D/TSC.COM ::/
for c in pentium pentium3; do
  cp $D/a.img $D/$c.img; rm -f $D/$c.ser
  timeout 60 qemu-system-i386 -cpu $c -m 32 -display none -serial file:$D/$c.ser -monitor none -drive file=$D/$c.img,format=raw,if=floppy -boot a -option-rom $D/rom.bin
  ok() { if eval "$2"; then echo "ok     $c: $1"; else echo "FEHLER $c: $1"; F=1; fi; }
  ok "Kern meldet CR4 vom BIOS" "grep -aqE 'CR4 vom BIOS F' $D/$c.ser"
  ok "Programm mit RDTSC laeuft" "mtype -i $D/$c.img ::/TSC.TXT 2>/dev/null | grep -q TSC-LAEUFT"
  ok "danach laeuft DOS weiter" "mdir -i $D/$c.img ::/ENDE.TXT >/dev/null 2>&1"
done
cat > $D/lang.asm <<'A'
        org 100h
        cpu 586
        mov  dx, los
        mov  ah, 9
        int  21h
        xor  ax, ax
        mov  es, ax
        mov  cx, [es:46Ch]
.m:     rdtsc                           ; etwa 10 s lang, dazwischen kommt TSD
        mov  [alt], eax
        mov  [alt+4], edx
        rdtsc
        sub  eax, [alt]
        sbb  edx, [alt+4]
        js   .falsch
        or   eax, edx
        jz   .falsch
        mov  ax, [es:46Ch]
        sub  ax, cx
        cmp  ax, 182
        jb   .m
        mov  dx, gut
        jmp  .a
.falsch: mov dx, schl
.a:     mov  ah, 9
        int  21h
        mov  ax, 4C00h
        int  21h
los:    db "LOS",13,10,"$"
gut:    db "TSC-VORWAERTS",13,10,"$"
schl:   db "TSC-FALSCH",13,10,"$"
alt     dq 0
A
nasm -f bin -o $D/TSC.COM $D/lang.asm || exit 1; cp $D/a.img $D/tsd.img; mcopy -o -i $D/tsd.img $D/TSC.COM ::/; rm -f $D/tsd.ser; G=$D/g.$$; c=pentium
timeout 60 qemu-system-i386 -cpu $c -m 32 -display none -serial file:$D/tsd.ser -monitor none -drive file=$D/tsd.img,format=raw,if=floppy -boot a -chardev socket,path=$G,server=on,wait=off,id=g -gdb chardev:g &
for i in $(seq 40); do grep -aq 'starte A:.COMMAND' $D/tsd.ser 2>/dev/null && break; sleep .5; done; sleep 4; python3 test/k32/tsd.py $G > $D/tsd.txt; wait; rm -f $G
ok "TSD im Lauf gesetzt ($(cat $D/tsd.txt))" "grep -q 'CR4 danach 4' $D/tsd.txt"
ok "RDTSC mit Ausnahme: Zaehler laeuft vorwaerts" "mtype -i $D/tsd.img ::/TSC.TXT 2>/dev/null | grep -q TSC-VORWAERTS"
ok "RDTSC mit Ausnahme: danach laeuft DOS weiter" "mdir -i $D/tsd.img ::/ENDE.TXT >/dev/null 2>&1"
exit $F
