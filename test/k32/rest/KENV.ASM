org 100h
 mov ax,[2Ch]
 mov es,ax
 call hx
 mov al,' '
 call c
 xor di,di
 mov cx,24
.l: mov al,[es:di]
 inc di
 cmp al,32
 jae .z
 mov al,'_'
.z: and al,7Fh
 call c
 loop .l
 mov ax,es
 dec ax
 mov es,ax
 mov al,' '
 call c
 mov ax,[es:3]
 call hx
 mov al,10
 call c
 mov ax,4C00h
 int 21h
%include "../zus/AUS.INC"
