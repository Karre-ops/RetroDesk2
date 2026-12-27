; R "text": Register nach dem Aufruf: CF AX BX CX DX
%macro R 1
    call reg
    db %1,0
%endmacro
%macro I 1
    int 21h
    R %1
%endmacro
section .text
