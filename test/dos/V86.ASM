; V86.COM: kleinster V86-Monitor (wie EMM386: DOS laeuft danach im V86-Modus), bleibt resident. Fuer test/usbfehler.sh:
; RDUSB.SYS muss merken, dass der Prozessor nach dem Laden in den V86-Modus gegangen ist (16.12.2026).
; Kein Paging, IOPL 3, alle Ports frei. Software-INTs kommen als #GP und gehen an den Vektor im Realmodus, INT 15h AH=87h
; kopiert der Monitor selbst. Jeder andere privilegierte Befehl (LGDT, MOV CR0 ...) haelt an und schreibt "V86-GP".
cpu 386
org 100h
bits 16
    jmp  start
align 8
gdt:    dq 0
g_c:    dw 0FFFFh, 0
        db 0, 9Ah, 40h, 0        ; 08 Monitor-Code
g_d:    dw 0FFFFh, 0
        db 0, 92h, 40h, 0        ; 10 Monitor-Daten, Stapel
        dw 0FFFFh, 0
        db 0, 92h, 0CFh, 0       ; 18 flach 4 GB
g_t:    dw 104 + 8192, 0
        db 0, 89h, 0, 0          ; 20 TSS
gdtr:   dw 39
        dd 0
idtr:   dw 2047
        dd 0
bits 32
%assign i 0
stubs:
%rep 256
    align 16
%if i = 13
    jmp  near gp                 ; der Prozessor legt selbst einen Fehlercode ab
%else
    push dword i
    jmp  near irq
%endif
%assign i i+1
%endrep
; Rahmen ab EBP: PUSHAD (EAX +28, ECX +24, ESI +4), Nummer/Fehlercode +32, EIP +36, CS +40, EFLAGS +44, ESP +48, SS +52, ES +56
irq:    pushad
    mov  ebp, esp
    mov  ax, 18h
    mov  ds, ax
    mov  es, ax
    cld
    mov  edx, [ebp+32]
spiegeln:
    movzx esi, word [ebp+52]
    shl  esi, 4
    sub  word [ebp+48], 6
    movzx edi, word [ebp+48]
    add  esi, edi
    mov  ax, [ebp+36]
    mov  [esi], ax
    mov  ax, [ebp+40]
    mov  [esi+2], ax
    mov  ax, [ebp+44]
    mov  [esi+4], ax
    and  dword [ebp+44], ~300h
    mov  ax, [edx*4]
    mov  [ebp+36], ax
    mov  ax, [edx*4+2]
    mov  [ebp+40], ax
raus:   popad
    add  esp, 4
    iretd
gp: pushad
    mov  ebp, esp
    mov  ax, 18h
    mov  ds, ax
    mov  es, ax
    cld
    movzx esi, word [ebp+40]
    shl  esi, 4
    add  esi, [ebp+36]
    mov  al, [esi]
    cmp  al, 0F4h                ; HLT: weiter (der Wartende fragt selbst neu ab)
    jne  g1
    inc  word [ebp+36]
    jmp  raus
g1: cmp  al, 0CDh
    jne  panik
    movzx edx, byte [esi+1]
    add  word [ebp+36], 2
    cmp  dl, 15h
    jne  spiegeln
    cmp  byte [ebp+29], 87h
    jne  spiegeln
    movzx ebx, word [ebp+56]
    shl  ebx, 4
    movzx eax, word [ebp+4]
    add  ebx, eax
    mov  esi, [ebx+12h]
    and  esi, 0FFFFFFh
    mov  al, [ebx+17h]
    shl  eax, 24
    or   esi, eax
    mov  edi, [ebx+1Ah]
    and  edi, 0FFFFFFh
    mov  al, [ebx+1Fh]
    shl  eax, 24
    or   edi, eax
    movzx ecx, word [ebp+24]
    shr  ecx, 1
    rep  movsd
    mov  byte [ebp+29], 0
    and  byte [ebp+44], 0FEh
    jmp  raus
panik:
    mov  edi, 0B8000h + 24*160
    mov  esi, 0
p1: mov  al, [cs:t_gp+esi]
    mov  ah, 4Fh
    stosw
    inc  esi
    cmp  esi, 6
    jb   p1
    cli
    hlt
t_gp:   db 'V86-GP'
pm: mov  ax, 10h
    mov  ds, ax
    mov  ss, ax
    mov  esp, stapel
    mov  ax, 20h
    ltr  ax
    movzx eax, word [seg_]
    push eax                     ; GS FS DS ES SS ESP EFLAGS CS EIP
    push eax
    push eax
    push eax
    push eax
    push dword 0FFF0h
    push dword 23202h            ; VM, IOPL 3, IF
    push eax
    push dword drin
    iretd
align 4
seg_:   dw 0
bits 16
drin:   mov dx, t_ok
    mov  ah, 9
    int  21h
    mov  dx, ende + 15
    shr  dx, 4
    mov  ax, 3100h
    int  21h
t_ok:   db 'V86-Monitor geladen', 13, 10, '$'
start:
    cld
    mov  di, tss                 ; TSS und Portkarte: alles frei
    mov  cx, (ende - tss) / 2
    xor  ax, ax
    rep  stosw
    mov  word [tss+4], stapel
    mov  word [tss+8], 10h
    mov  word [tss+102], 104
    mov  byte [tss+104+8192], 0FFh
    mov  di, idt
    mov  ax, stubs + 15
    and  ax, 0FFF0h
    mov  cx, 256
s1: stosw
    mov  word [di], 8
    mov  word [di+2], 8E00h
    mov  word [di+4], 0
    add  di, 6
    add  ax, 16
    loop s1
    mov  ax, cs
    mov  [seg_], ax
    movzx eax, ax
    shl  eax, 4
    or   [g_c+2], eax            ; Basis Bit 0-19
    or   [g_d+2], eax
    lea  ecx, [eax+tss]
    or   [g_t+2], ecx
    lea  ecx, [eax+gdt]
    mov  [gdtr+2], ecx
    add  eax, idt
    mov  [idtr+2], eax
    in   al, 92h                 ; A20 an
    or   al, 2
    and  al, 0FEh
    out  92h, al
    cli
    lgdt [gdtr]
    lidt [idtr]
    mov  eax, cr0
    or   al, 1
    mov  cr0, eax
    jmp  dword 8:pm
align 16
section .bss
alignb 16
idt:    resb 2048
tss:    resb 104 + 8192 + 8
    resb 1024
stapel: resb 16
ende:
