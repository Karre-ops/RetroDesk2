; START.INC - Pruefungen beim Start, gemeinsam fuer K16.ASM (Startstueck in RDKERN.SYS) und LADER.ASM (KERNEL.SYS), GPL v2 oder spaeter.
; DS = CS. Bis cpu_da durch ist, nur Befehle des 8088.

; CF = 1: aelter als 386. Auf dem 8088 stehen die Flagbits 12 bis 15 fest auf 1, beim 286 sind sie im Realmodus 0, ab dem 386 lassen sich 12 bis 14 setzen und loeschen
cpu_da:
        pushf
        pop  cx                         ; danach wieder wie vorher: NT darf nicht stehen bleiben, sonst scheitert IRET im Schutzmodus (BIOS, Treiber)
        push cx
        pop  ax
        and  ax, 0FFFh
        push ax
        popf
        pushf
        pop  ax
        and  ax, 0F000h
        cmp  ax, 0F000h
        je   cpu_x
        or   ax, 7000h
        push ax
        popf
        pushf
        pop  ax
        and  ax, 7000h
        jnz  cpu_ok
cpu_x:  push cx
        popf
        stc
        ret
cpu_ok: push cx
        popf
        clc
        ret

; Speicher unter 640 KB (i_conv) und ab 1 MB am Stueck (i_ext), beides in KB. Ab 1 MB: E820, sonst E801, sonst 88h
speicher:
        int  12h
        mov  [i_conv], ax
        xor  ebx, ebx
e8:     mov  eax, 0E820h
        mov  edx, 534D4150h
        mov  ecx, 20
        mov  di, puf
        int  15h
        jc   e8_e
        cmp  eax, 534D4150h
        jne  e8_e
        cmp  dword [puf+16], 1
        jne  e8_n
        cmp  dword [puf+4], 0
        jne  e8_n
        mov  eax, [puf]
        cmp  eax, 100000h
        ja   e8_n
        mov  ecx, [puf+8]
        cmp  dword [puf+12], 0
        je   e8_k
        mov  ecx, 0FFFFFFFFh
        sub  ecx, eax
e8_k:   add  ecx, eax                   ; Ende
        jnc  e8_o
        mov  ecx, 0FFFFFC00h
e8_o:   sub  ecx, 100000h
        jbe  e8_n
        shr  ecx, 10
        mov  [i_ext], ecx
        jmp  short sp_x
e8_n:   or   ebx, ebx
        jnz  e8
e8_e:   xor  cx, cx
        xor  dx, dx
        mov  ax, 0E801h
        stc                             ; manches BIOS laesst CF stehen, wenn es die Funktion nicht kennt
        int  15h
        jc   e88
        or   cx, cx
        jz   e801a
        mov  ax, cx
        mov  bx, dx
e801a:  movzx eax, ax
        movzx ebx, bx
        cmp  eax, 3C00h                 ; mehr als 15 MB unter 16 MB: kein gueltiges Ergebnis
        ja   e88
        cmp  eax, 3C00h
        jb   e801b
        shl  ebx, 6
        add  eax, ebx
e801b:  or   eax, eax
        jz   e88
        mov  [i_ext], eax
        jmp  short sp_x
e88:    mov  ah, 88h
        clc                             ; alte BIOS lassen CF stehen, hier noch von E801 gesetzt
        int  15h
        jnc  e88a                       ; das BIOS kennt die Funktion nicht: kein Speicher ueber 1 MB
        xor  ax, ax
e88a:   movzx eax, ax
        mov  [i_ext], eax
sp_x:   ret

; A20 einschalten: BIOS, Port 92h, Tastaturcontroller. ZF = an
a20:    call a20t
        jz   a20x
        mov  ax, 2401h
        int  15h
        call a20t
        jz   a20x
        in   al, 92h
        or   al, 2
        and  al, 0FEh
        out  92h, al
        call a20t
        jz   a20x
        call kbw
        mov  al, 0D1h
        out  64h, al
        call kbw
        mov  al, 0DFh
        out  60h, al
        call kbw
        mov  cx, 100
a20l:   call a20t
        jz   a20x
        push cx
        xor  cx, cx
        loop $
        pop  cx
        loop a20l
        or   al, 1
a20x:   ret
kbw:    xor  cx, cx
kbw1:   in   al, 64h
        test al, 2
        loopnz kbw1
        ret
a20t:   push ds                         ; ZF = 1, wenn 0:500h und FFFF:510h verschieden sind
        push es
        xor  ax, ax
        mov  ds, ax
        dec  ax
        mov  es, ax
        mov  bx, [500h]
        mov  ax, bx
        inc  ax
        mov  [500h], ax
        wbloop: jmp short $+2
        cmp  [es:510h], ax
        mov  [500h], bx
        jne  a20an
        mov  ax, bx                     ; gleich: noch ein zweiter Wert gegen Zufall
        xor  ax, 55AAh
        mov  [500h], ax
        cmp  [es:510h], ax
        mov  [500h], bx
        jne  a20an
        or   al, 1
        jmp  short a20tx
a20an:  xor  ax, ax
a20tx:  pop  es
        pop  ds
        ret

t_cpu:  db  13, 10, 'RD2: Dieser Kern braucht einen 386 oder neuer.', 0
t_v86:  db  13, 10, 'RD2: Der Prozessor ist schon im Schutzmodus.', 0
t_mem:  db  13, 10, 'RD2: Dieser Kern braucht mindestens 3 MB Speicher.', 0
t_a20:  db  13, 10, 'RD2: A20 laesst sich nicht einschalten.', 0
puf:    times 24 db 0
