; SCHAU.ASM - Textbildschirm auf die Standardausgabe (test/usbprobe.sh: Meldungen aus der CONFIG.SYS)
org 100h
  mov ax,0B800h
  mov es,ax
  xor si,si
  mov bh,25
z: mov cx,80
s: mov dl,[es:si]
  add si,2
  mov ah,2
  int 21h
  loop s
  mov dl,13
  int 21h
  mov dl,10
  int 21h
  dec bh
  jnz z
  ret
