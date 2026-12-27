cpu 586
org 100h
%include "K.INC"
 mov sp,3F00h
 mov si,t
 call s
 mov al,[82h]
 call c
 mov al,' '
 call c
 mov al,[82h]
 mov dx,0
 cmp al,'1'
 jne .2
 mov eax,dr7
 R 'MOV EAX,DR7'
 jmp e
.2: cmp al,'2'
 jne .3
 smsw ax
 lmsw ax
 R 'LMSW'
 jmp e
.3: cmp al,'3'
 jne .4
 sgdt [puf]
 sidt [puf]
 R 'SGDT SIDT'
 jmp e
.4: cmp al,'4'
 jne .5
 rdtsc
 R 'RDTSC'
 jmp e
.5: cmp al,'5'
 jne .6
 mov cx,10h
 mov dx,0
 rdmsr
 R 'RDMSR 10h'
 jmp e
.6: cmp al,'6'
 jne .7
 mov ax,2505h
 mov dx,h
 int 21h
 mov ax,9
 bound ax,[grz]
 mov ax,[n]
 R 'BOUND: Aufrufe'
 mov ax,2501h
 mov dx,h1
 int 21h
 mov word [n],0
 pushf
 pop ax
 or ax,100h
 push ax
 popf
 nop
 in al,64h
 nop
 nop
 pushf
 pop ax
 and ax,0FEFFh
 push ax
 popf
 mov ax,[n]
 R 'Einzelschritte mit IN AL,64h'
 mov word [n],0
 db 0F1h
 mov ax,[n]
 R 'ICEBP: Aufrufe'
 mov ax,2504h
 mov dx,h1
 int 21h
 mov word [n],0
 mov al,7Fh
 add al,1
 into
 mov ax,[n]
 R 'INTO: Aufrufe'
 jmp e
.7: cmp al,'7'
 jne .8
 mov eax,cr0
 mov cr0,eax
 mov eax,cr4
 R 'MOV CR4'
 jmp e
.8: cmp al,'8'
 jne .9
 cli
 mov dx,64h
 mov di,puf
 insb
 mov cx,3
 mov dx,92h
 mov di,puf
 rep insb
 sti
 R 'INSB 64h, REP INSB 92h'
 jmp e
.9: mov dx,2
 mov ax,40h
 mov es,ax
 mov ax,2506h
 mov dx,h6
 int 21h
 db 0Fh,0FFh
 mov ax,[n]
 R 'Befehl unbekannt mit eigenem INT 6'
e: mov ax,4C00h
 int 21h
h: inc word [cs:n]
 push bp
 mov bp,sp
 add word [bp+2],4
 pop bp
 iret
h6: inc word [cs:n]
 push bp
 mov bp,sp
 add word [bp+2],2
 pop bp
 iret
h1: inc word [cs:n]
 iret
n: dw 0
grz: dw 0,5
puf: times 16 db 0
t: db 'Fall ',0
%include "REG.INC"
