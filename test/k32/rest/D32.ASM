; DPMI-Faelle als 32-Bit-Client; Fall = 1. Zeichen der Parameter
cpu 386
org 100h
%include "K.INC"
 mov sp,stapel
 mov [psp],cs
 mov ah,4Ah
 mov bx,1000h
 int 21h
 mov al,[82h]
 mov [fall],al
 mov si,t0
 call s
 mov al,[fall]
 call c
 mov al,10
 call c
 mov ax,1687h
 int 2Fh
 or ax,ax
 jnz kein
 mov [ein],di
 mov [ein+2],es
 mov bx,si
 or bx,bx
 jnz .g
 inc bx
.g: mov ah,48h
 int 21h
 mov es,ax
 mov ax,1
 call far [ein]
 jc kein
 mov [dsel],ds
 push ds
 pop es
 xor eax,eax
 xor ebx,ebx
 xor ecx,ecx
 xor edx,edx
 xor esi,esi
 xor edi,edi
 movzx esp,sp
 mov al,[fall]
 cmp al,'B'
 je fB
 cmp al,'V'
 je fV
 cmp al,'E'
 je fE
 cmp al,'W'
 je fW
 cmp al,'N'
 je fN
 cmp al,'Z'
 je fZ
 cmp al,'K'
 je fK
 cmp al,'G'
 je fG
 cmp al,'D'
 je fD
 cmp al,'C'
 je fC
 cmp al,'I'
 je fI
 cmp al,'X'
 je fX
 cmp al,'F'
 je fF
 cmp al,'P'
 je fP
 cmp al,'T'
 je fT
 cmp al,'H'
 je fH
 cmp al,'M'
 je fM
 cmp al,'S'
 je fStk
 jmp ende
kein: mov si,tk
 call s
ende: mov ax,4C00h
 int 21h
; --- Bloecke zu 64 KB
fB: mov edi,info
 mov ax,0500h
 int 31h
 mov ax,[info+2]
 mov bx,0
 mov cx,0
 mov dx,0
 R 'groesster Block (64-KB-Einheiten in AX)'
 xor bp,bp
.l: mov ax,0501h
 mov bx,1
 mov cx,0
 int 31h
 jc .e
 inc bp
 cmp bp,2000
 jb .l
.e: mov bx,bp
 R '0501h: Fehler AX, Zahl der 64-KB-Bloecke BX'
 mov edi,info
 mov ax,0500h
 int 31h
 mov ax,[info+2]
 R 'danach noch frei laut 0500h (AX x 64 KB)'
 jmp ende
; --- 0503h
fV: mov edi,info
 mov ax,0500h
 int 31h
 mov ax,[info+2]
 mov cx,6
 mul cx
 mov cx,10
 div cx
 mov [gr],ax
 mov bx,ax
 mov cx,0
 mov ax,0501h
 int 31h
 mov [h],si
 mov [h+2],di
 mov dx,0
 R '0501h 60 Prozent'
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 mov bx,[gr]
 shr bx,1
 mov cx,0
 int 31h
 mov dx,0
 R '0503h auf die Haelfte verkleinern'
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 mov bx,[gr]
 inc bx
 mov cx,0
 int 31h
 mov dx,0
 R '0503h um 64 KB vergroessern (falls Handle noch gilt)'
 jmp ende
; --- 4B00h mit Umgebung 0
fE: mov ax,[psp]
 mov [pbe+4],ax
 mov [pbe+8],ax
 mov [pbe+12],ax
 mov word [ruf+1Ch],4B00h
 mov word [ruf+24h],ax
 mov word [ruf+22h],ax
 mov word [ruf+14h],kenv
 mov word [ruf+10h],pbe
 mov edi,ruf
 mov ax,0300h
 mov bx,21h
 xor cx,cx
 int 31h
 mov ax,[ruf+1Ch]
 mov bx,[ruf+20h]
 mov cx,0
 mov dx,0
 R '4B00h: AX Flags'
 jmp ende
; --- 0503h knapp: 80 Prozent, dann auf 70
fW: mov edi,info
 mov ax,0500h
 int 31h
 mov ax,[info+2]
 mov cx,8
 mul cx
 mov cx,10
 div cx
 mov [gr],ax
 mov bx,ax
 mov cx,0
 mov ax,0501h
 int 31h
 mov [h],si
 mov [h+2],di
 mov dx,0
 R '0501h 80 Prozent'
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 mov bx,[gr]
 sub bx,16
 mov cx,0
 int 31h
 mov dx,0
 R '0503h um 1 MB verkleinern'
 jnc ende
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 mov bx,[gr]
 inc bx
 mov cx,0
 int 31h
 mov dx,0
 R '0503h um 64 KB vergroessern'
 jmp ende
; --- 0100h BX=0
fN: lsl eax,[csel0]
 mov ax,cs
 mov bx,0
 mov cx,ds
 mov dx,0
 R 'CS, -, DS'
 mov ax,0100h
 mov bx,0
 int 31h
 R '0100h BX=0'
 mov ax,cs
 lsl ebx,ax
 mov cx,0
 R 'Grenze CS in BX'
 jmp ende
; --- Division durch 0 mit 0205h
fZ: mov ax,0205h
 mov bl,0
 mov cx,cs
 mov edx,h0
 int 31h
 mov dx,0
 mov bx,0
 R '0205h INT 0'
 xor cx,cx
 mov ax,1
.d: div cx
 mov ax,[cs:n0]
 R 'nach DIV 0 (AX = Aufrufe des Behandlers)'
 jmp ende
h0: push ds
 mov ds,[cs:dsel]
 inc word [n0]
 pop ds
 add dword [ss:esp],2
 iretd
; --- INT 24h im Schutzmodus
fK: mov ax,0205h
 mov bl,24h
 mov cx,cs
 mov edx,h24
 int 31h
 mov ah,3Dh
 mov word [ruf+1Ch],3D00h
 mov ax,[psp]
 mov word [ruf+24h],ax
 mov word [ruf+14h],dat
 mov edi,ruf
 mov ax,0300h
 mov bx,21h
 xor cx,cx
 int 31h
 mov ax,[ruf+1Ch]
 mov bx,[ruf+20h]
 mov cx,[n0]
 mov dx,0
 R '3D B: AX, Flags, CX = Aufrufe des Behandlers'
 jmp ende
h24: push ds
 mov ds,[cs:dsel]
 inc word [n0]
 pop ds
 mov al,3
 iretd
fC: mov ax,0205h
 mov bl,23h
 mov cx,cs
 mov edx,h24
 int 31h
 mov ax,40h
 mov es,ax
 cli
 mov word [es:1Ah],1Eh
 mov word [es:1Ch],20h
 mov word [es:1Eh],2E03h
 sti
 push ds
 pop es
 mov ah,8
 int 21h
 mov cx,[n0]
 mov bx,0
 mov dx,0
 R 'nach Strg+C, CX = Aufrufe des Behandlers fuer INT 23h'
 jmp ende
; --- G-Bit ueber 0009h
fG: mov ax,0
 mov cx,1
 int 31h
 mov bx,ax
 mov ax,8
 mov cx,0Fh
 mov dx,0FFFFh
 int 31h
 mov ax,9
 mov cx,0C0F2h
 int 31h
 lsl eax,ebx
 mov edx,eax
 shr eax,16
 mov cx,0
 mov bx,0
 R '0008h FFFFF, 0009h mit G=1: Grenze AX:DX (Soll FFFF FFFF)'
 jmp ende
; --- 000Dh
fD: mov bx,4
 xor bp,bp
.l: mov ax,0Dh
 push bx
 or bx,7
 int 31h
 pop bx
 jc .n
 inc bp
.n: add bx,8
 cmp bx,80h
 jb .l
 mov ax,bp
 mov bx,0
 mov cx,0
 mov dx,0
 R '000Dh: so viele der ersten 16 Deskriptoren frei'
 jmp ende

; --- INTO
fI: mov ax,0205h
 mov bl,4
 mov cx,cs
 mov edx,hI
 int 31h
 mov al,7Fh
 add al,1
 into
 mov ax,[n0]
 R 'INTO: AX = Aufrufe'
 jmp ende
hI: push ds
 mov ds,[cs:dsel]
 inc word [n0]
 pop ds
 iretd
; --- Ausnahme 13 mit 0203h
fX: mov ax,0203h
 mov bl,13
 mov cx,cs
 mov edx,hX
 int 31h
 mov ax,0FFF7h
 mov es,ax
 nop
 mov ax,[n0]
 mov bx,[fe]
 push ds
 pop es
 R 'Ausnahme 13: AX = Aufrufe, BX = Fehlercode'
 jmp ende
hX: push ds
 mov ds,[cs:dsel]
 inc word [n0]
 push eax
 mov eax,[ss:esp+14]
 mov [fe],ax
 pop eax
 pop ds
 add dword [ss:esp+12],2
 o32 retf
fe: dw 0
; --- Flags bei 0301h
fF: mov ax,[psp]
 mov word [ruf+2Ch],ax
 mov word [ruf+2Ah],rmf
 mov word [ruf+20h],1
 mov edi,ruf
 mov ax,0301h
 xor bx,bx
 xor cx,cx
 int 31h
 mov ax,[ruf+1Ch]
 mov cx,[ruf+20h]
 R '0301h mit CF=1: Flags in der Funktion (AX), danach CX'
 jmp ende
rmf: pushf
 pop ax
 stc
 retf
; --- INT 21h mit Praefix im Schutzmodus
fP: mov ax,3000h
 db 2Eh
 int 21h
 R 'INT 21h mit Praefix'
 jmp ende
; --- Einzelschritt mit 0205h
fT: mov ax,0205h
 mov bl,1
 mov cx,cs
 mov edx,hI
 int 31h
 pushf
 pop ax
 or ax,100h
 push ax
 popf
 nop
 nop
 nop
 pushf
 pop ax
 and ax,0FEFFh
 push ax
 popf
 mov ax,[n0]
 R 'Einzelschritte (AX)'
 jmp ende
; --- Haltepunkt 0B00h bis 0B03h: Schreiben auf ein Wort meldet INT 1
fH: mov ax,0205h
 mov bl,1
 mov cx,cs
 mov edx,hI
 int 31h
 mov ax,6
 mov bx,ds
 int 31h
 add dx,ziel
 adc cx,0
 mov bx,cx
 mov cx,dx
 mov dx,0102h
 mov ax,0B00h
 int 31h
 mov cx,0
 mov dx,0
 mov [h],bx
 mov bx,0
 R '0B00h'
 mov word [ziel],1
 nop
 mov ax,0B02h
 mov bx,[h]
 int 31h
 mov bx,[n0]
 R '0B02h: AX = getroffen, BX = INT 1'
 mov ax,0B03h
 mov bx,[h]
 int 31h
 mov ax,0B02h
 mov bx,[h]
 int 31h
 mov bx,0
 R '0B02h nach 0B03h'
 mov ax,0B01h
 mov bx,[h]
 int 31h
 mov word [ziel],2
 mov ax,[n0]
 mov bx,0
 R '0B01h, danach INT 1 (AX)'
 jmp ende
ziel: dw 0
; --- Koprozessor: 0E01h mit EM = 1 gibt Ausnahme 7
fM: mov ax,0203h
 mov bl,7
 mov cx,cs
 mov edx,h7
 int 31h
 mov ax,0E01h
 mov bx,2
 int 31h
 fnop
 mov ax,0E01h
 mov bx,1
 int 31h
 fnop
 mov ax,0E00h
 int 31h
 and ax,3
 mov bx,[n0]
 mov cx,0
 mov dx,0
 R '0E01h: AX = Zustand, BX = Ausnahmen 7'
 jmp ende
h7: push ds
 mov ds,[cs:dsel]
 inc word [n0]
 pop ds
 add dword [ss:esp+12],2
 o32 retf
; --- 0503h: ein Block aus Stuecken, die nicht in der Reihenfolge des Speichers liegen, verkleinern; der Inhalt bleibt
%macro GR 1                              ; Block h auf %1 Bytes
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 xor bx,bx
 mov cx,%1
 int 31h
 mov [bl_],cx
 mov [bl_+2],bx
 mov [h],si
 mov [h+2],di
%endmacro
fStk: mov ax,0501h
 xor bx,bx
 mov cx,0A000h
 int 31h
 mov [h],si
 mov [h+2],di
 mov ax,0501h
 xor bx,bx
 mov cx,0A000h
 int 31h
 push si
 push di
 GR 0F000h
 pop di
 pop si
 mov ax,0502h
 int 31h
 mov ax,0503h
 mov si,[h]
 mov di,[h+2]
 mov bx,1
 mov cx,8000h
 int 31h
 mov [h],si
 mov [h+2],di
 mov [bl_],cx
 mov [bl_+2],bx
 xor ax,ax
 mov cx,1
 int 31h
 mov [fsel],ax
 mov bx,ax
 mov ax,8
 mov cx,0Fh
 mov dx,0FFFFh
 int 31h
 call basen
 mov es,[fsel]
 xor edi,edi
 xor eax,eax
.a: mov [es:edi],eax
 inc eax
 add edi,1000h
 cmp eax,24
 jb .a
 GR 0D000h
 call basen
 mov ax,0501h                            ; was frei wurde, nimmt der naechste und ueberschreibt es
 xor bx,bx
 mov cx,8000h
 int 31h
 mov [bl_],cx
 mov [bl_+2],bx
 push dword [bl_]
 mov ax,6
 mov bx,[fsel]
 int 31h
 mov [bl_],dx
 mov [bl_+2],cx
 mov eax,[bl_]
 mov [alt_],eax
 pop dword [bl_]
 call basen
 mov es,[fsel]
 xor edi,edi
 mov ecx,8000h
 mov al,0FFh
 cld
 a32 rep stosb
 mov eax,[alt_]
 mov [bl_],eax
 call basen
 mov es,[fsel]
 xor edi,edi
 xor eax,eax
 xor ecx,ecx
.p: cmp [es:edi],eax
 je .g
 inc cx
.g: inc eax
 add edi,1000h
 cmp eax,13
 jb .p
 push ds
 pop es
 mov bx,0
 mov dx,0
 clc
 R '0503h aus Stuecken verkleinert: AX = Seiten, CX = falsche'
 jmp ende
basen: mov ax,7
 mov bx,[fsel]
 mov cx,[bl_+2]
 mov dx,[bl_]
 int 31h
 ret
bl_: dd 0
alt_: dd 0
fsel: dw 0
csel0: dw 0
ein: dd 0
dsel: dw 0
fall: db 0
gr: dw 0
h: dw 0,0
n0: dw 0
t0: db 'Fall ',0
tk: db 'kein DPMI',13,10,0
dat: db 'B:\X.X',0
kenv: db 'A:\KENV.COM',0
pbe: dw 0,80h,0,5Ch,0,6Ch,0
align 4
psp: dw 0
info: times 48 db 0
ruf: times 50 db 0
%include "REG.INC"
 align 16
 times 2048 db 0
stapel:
