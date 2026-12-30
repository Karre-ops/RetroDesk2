; VERSTECK.ASM - Optionsrom fuer QEMU (test/mehrplatten.py): das BIOS kennt danach nur noch ANZ Festplatten, 80h ist die Platte Nummer ERST. Die uebrigen gibt es fuer INT 13h nicht.
; Haengt sich in INT 19h, dann steht die Liste der Platten fest; das alte INT 13h liegt auf Vektor F1h, das alte INT 19h auf F2h. GPL v2 oder spaeter. (c) 2026 Karsten
        org 0
        db 55h, 0AAh, 1
        push ds
        push ax
        xor ax, ax
        mov ds, ax
        mov ax, [19h * 4]
        mov [0F2h * 4], ax
        mov ax, [19h * 4 + 2]
        mov [0F2h * 4 + 2], ax
        mov word [19h * 4], i19
        mov [19h * 4 + 2], cs
        pop ax
        pop ds
        xor ax, ax
        retf
i19:    xor ax, ax
        mov ds, ax
        mov ax, [13h * 4]
        mov [0F1h * 4], ax
        mov ax, [13h * 4 + 2]
        mov [0F1h * 4 + 2], ax
        mov word [13h * 4], i13
        mov [13h * 4 + 2], cs
        mov byte [475h], ANZ
        jmp far [0F2h * 4]
i13:    test dl, 80h
        jz .alt
        cmp dl, 80h + ANZ
        jae .nein
        add dl, ERST
.alt:   int 0F1h
        sti                             ; laesst CF stehen
        retf 2
.nein:  mov ah, 1
        stc
        sti
        retf 2
        times 512 - ($ - $$) db 0
