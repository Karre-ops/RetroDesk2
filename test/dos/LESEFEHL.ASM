; LESEFEHL.COM - Testhilfe (test/lesefehler.sh): INT 13h meldet fuer LBA TS..TS+TN-1 der Diskette A "Sektor nicht gefunden", die Sektoren
; davor werden uebertragen. Rollen an (Scroll Lock) = Diskette wieder lesbar. SPDX-License-Identifier: GPL-2.0-or-later
%ifndef SPT
%define SPT 18  ; Sektoren je Spur: 18 = 1,44 MB, 9 = 360 KB
%endif
RES equ 300h        ; unbenutzte Interruptvektoren C0h.. (0:300h)
org 100h
 xor ax,ax
 mov es,ax
 mov si,res
 mov di,RES
 mov cx,resend-res
 cld
 rep movsb
 mov ax,[es:4ch]
 mov [es:RES+old-res],ax
 mov ax,[es:4eh]
 mov [es:RES+old-res+2],ax
 cli
 mov word [es:4ch],RES
 mov word [es:4eh],0
 sti
 mov ax,4c00h
 int 21h
res:
 cmp ah,2
 jne w
 or dl,dl
 jne w
 push ds
 push ax
 xor ax,ax
 mov ds,ax
 test byte [417h],10h
 pop ax
 pop ds
 jnz w
 push bx
 push cx
 push dx
 push ax
 mov al,ch
 mov bl,2*SPT
 mul bl
 mov bx,ax
 mov al,dh
 mov ah,SPT
 mul ah
 add bx,ax
 dec cl
 mov ch,0
 add bx,cx      ; bx = Start-LBA
 pop ax
 push ax
 mov cx,TS
 sub cx,bx      ; cx = Sektoren vor dem Fehler
 js  after
 mov ah,0
 cmp cx,ax
 jae raus
 pop ax
 mov al,cl      ; so viele gehen noch
 pop dx
 pop cx
 pop bx
 or al,al
 jz fe
 mov ah,2
 pushf
 call far [cs:RES+old-res]
fe: mov ax,0400h
 inc word [cs:RES+cnt-res]
 push bp
 mov bp,sp
 or byte [bp+6],1
 pop bp
 iret
after:
 neg cx
 cmp cx,TN
 jae raus
 pop ax
 mov al,0
 pop dx
 pop cx
 pop bx
 jmp fe
raus: pop ax
 pop dx
 pop cx
 pop bx
w: jmp far [cs:RES+old-res]
old: dd 0
cnt: dw 0
resend:
