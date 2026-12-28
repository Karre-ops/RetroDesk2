; VEK8.COM - Testprogramm fuer test/kmess.sh: Vektoren 8, 23h und 24h und die Betriebsart von Zaehler 0 nach stdout. GPL v2 oder spaeter.
; VEK8 3 stellt vorher Betriebsart 3 ein, wie es die meisten echten BIOS tun (SeaBIOS nimmt 2)
        org 100h
        cmp byte [82h], '3'
        jne .weiter
        cli
        mov al, 36h
        out 43h, al
        xor al, al
        out 40h, al
        out 40h, al
        sti
.weiter:
        mov ax, 3508h
        int 21h
        call paar
        mov ax, 3523h
        int 21h
        call paar
        mov ax, 3524h
        int 21h
        call paar
        cli
        mov al, 0E2h            ; Read-back: nur den Zustand
        out 43h, al
        in al, 40h
        sti
        shr al, 1
        and al, 7
        xor ah, ah
        call wort
        mov ah, 4Ch
        int 21h
paar:   push bx
        mov ax, es
        call wort
        pop ax
wort:   mov cx, 4               ; AX vierstellig, danach ein Leerzeichen
.z:     rol ax, 1
        rol ax, 1
        rol ax, 1
        rol ax, 1
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .a
        add al, 7
.a:     call zei
        pop ax
        loop .z
        mov al, ' '
zei:    push ax
        push dx
        mov dl, al
        mov ah, 2
        int 21h
        pop dx
        pop ax
        ret
