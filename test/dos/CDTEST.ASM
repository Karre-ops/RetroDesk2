; CDTEST.ASM - fragt die MSCDEX-Schnittstelle von RDCD.COM ab (test/cdrom.sh): 1500h, 150Bh, 150Ch, 1508h (Sektor 16)
org 100h
  mov ax,1500h
  xor bx,bx
  int 2Fh
  add bl,'0'
  mov [t1+8],bl
  add cl,'A'
  mov [t1+10],cl
  sub cl,'A'
  mov ax,150Bh
  xor bx,bx
  int 2Fh
  cmp bx,0ADADh
  jne aus
  or ax,ax
  jz aus
  mov ax,150Bh
  xor bx,bx
  push cx
  mov cx,2
  int 2Fh
  pop cx
  or ax,ax                      ; C: ist keine CD
  jnz aus
  mov byte [t1+12],'J'
aus:
  mov dx,t1
  mov ah,9
  int 21h
  mov ax,1508h
  push ds
  pop es
  mov bx,puf
  xor si,si
  mov di,16
  mov dx,1
  int 2Fh
  jc ende
  mov byte [puf+6],13
  mov byte [puf+7],10
  mov byte [puf+8],'$'
  mov dx,puf+1
  mov ah,9
  int 21h
ende:
  mov ax,4C00h
  int 21h
t1 db 'MSCDEX: ? ? N',13,10,'$'
puf:
