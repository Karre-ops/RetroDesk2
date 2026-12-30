; RDK0.ASM - Kopf eines Kerntreibers NAME.K32 (sdk/RD2K32.H), muss als erste Datei gelinkt werden. Mit -dZWEI der Kopf RDK2.
; Vorn ein DOS-Treiberkopf: DOS laedt die Datei, fragt an, bekommt "keine Einheiten, Ende am Anfang" und gibt alles wieder frei.
; SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
cpu 386
segment _TEXT use32 public align=16 class=CODE
segment _DATA use32 public align=16 class=DATA
segment _BSS use32 public align=16 class=BSS
group DGROUP _DATA _BSS
extern _TreiberStart, _edata, _end
global rdk_kopf
%ifdef ZWEI
extern _TreiberInfo
%endif
segment _TEXT
..start:
rdk_kopf:
        dd 0FFFFFFFFh
        dw 8000h, rdk_strat - rdk_kopf, rdk_int - rdk_kopf
        db 'RDK32$$ '
bits 16
rdk_rq: dd 0
rdk_strat:
        mov  [cs:rdk_rq-rdk_kopf], bx
        mov  [cs:rdk_rq-rdk_kopf+2], es
        retf
rdk_int:
        push ds
        push bx
        lds  bx, [cs:rdk_rq-rdk_kopf]
        mov  word [bx+3], 0100h
        mov  byte [bx+0Dh], 0
        mov  word [bx+0Eh], 0
        mov  [bx+10h], cs
        pop  bx
        pop  ds
        retf
bits 32
        times 64-($-rdk_kopf) db 0
%ifdef ZWEI
        db 'RDK2'
%else
        db 'RDK1'
%endif
        dd _TreiberStart                ; +68 Einsprung
        dd _edata                       ; +72 Ende der Daten im Bild
        dd _end                         ; +76 Speicher mit BSS
        dd 0                            ; +80 Bildgroesse (tools/rdkmod.py); dahinter Anzahl und Lagen der Verschiebungen
%ifdef ZWEI
        dd 0106h                        ; +84 Fassung der Schnittstelle, die er mindestens braucht
        dd 0                            ; +88 CRC-32 der ganzen Datei, dieses Feld dabei 0 (tools/rdkmod.py)
        dd _TreiberInfo                 ; +92 KTINFO
%else
        dd 0102h                        ; +84 Fassung der Schnittstelle
%endif
segment _DATA
        dd 0                            ; Daten nie leer
