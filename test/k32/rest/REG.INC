reg: pushf
    push ax
    push bx
    push cx
    push dx
    push si
    push bp
    push ds
    push cs
    pop ds
    mov bp,sp
    mov si,[ss:bp+16]
    call s
    mov [ss:bp+16],si
    mov al,' '
    call c
    mov al,'0'
    test word [ss:bp+14],1
    jz .n
    inc al
.n: call c
    mov al,' '
    call c
    mov ax,[ss:bp+12]
    call hx
    mov al,' '
    call c
    mov ax,[ss:bp+10]
    call hx
    mov al,' '
    call c
    mov ax,[ss:bp+8]
    call hx
    mov al,' '
    call c
    mov ax,[ss:bp+6]
    call hx
    mov al,13
    call c
    mov al,10
    call c
    pop ds
    pop bp
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    popf
    ret
%include "../zus/AUS.INC"
