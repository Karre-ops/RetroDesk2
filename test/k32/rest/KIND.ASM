org 100h
 mov si,t
 call s
 mov ax,4C07h
 int 21h
%include "../zus/AUS.INC"
t: db 'KIND laeuft',13,10,0
