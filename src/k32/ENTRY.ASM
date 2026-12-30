; ENTRY.ASM - Einsprung, Interrupt-Einsprungstuecke und V86-Wechsel des RD2-Kerns (docs/KERN32.md)
cpu 386
segment _TEXT use32 public align=16 class=CODE
segment _DATA use32 public align=16 class=DATA
segment _BSS use32 public align=16 class=BSS
segment _STAPEL use32 public align=4096 class=BSS
group DGROUP _DATA _BSS _STAPEL
extern kmain_, trap_, doppelt_, _edata, _end
global _kstapel, kstart, _tss, k_pgon_, v86_go_, v86_exit_, _go_esp, _isrtab, k_idle_, k_ret_, _gdt, dfein_, k_trap_, k_msr_, _msr_f, _msr_e, k_nstapel_, k_wechsel_, _nstapel, _huellen, _hziel, _hret

HUELLEN equ 32
segment _TEXT
..start:
kstart: mov  edi, _edata
        mov  ecx, _end
        sub  ecx, edi
        shr  ecx, 2
        inc  ecx
        xor  eax, eax
        cld
        rep  stosd
        mov  esp, stapel_ende
        push dword 2                    ; Flags: NT-Bit der 386-Pruefung weg, sonst scheitert IRET
        popfd
        mov  eax, ebx
        call kmain_
        jmp  $

; void k_pgon(u32 cr3, void *idtr): Paging an, flache Deskriptoren laden
k_pgon_:
        push ebx
        mov  ebx, edx
        mov  cr3, eax
        mov  eax, cr0
        and  eax, 0FFFEFFFFh            ; WP aus: der Kern darf ueberall schreiben
        and  eax, 09FFFFFFFh            ; Zwischenspeicher an (486+)
        or   eax, 80000000h
        mov  cr0, eax
        jmp  short .a
.a:     mov  eax, _tss
        mov  [g_tss+2], ax
        shr  eax, 16
        mov  [g_tss+4], al
        mov  [g_tss+7], ah
        lgdt [gdtr]
        jmp  08h:.b
.b:     mov  ax, 10h
        mov  ds, ax
        mov  es, ax
        mov  ss, ax
        xor  ax, ax
        mov  fs, ax
        mov  gs, ax
        lidt [ebx]
        mov  ax, 18h
        ltr  ax
        pop  ebx
        ret

; Interrupts: Fehlercode und Nummer auf den Stapel, dann gemeinsam weiter
%macro ISR 1
isr%1:
 %if %1 = 8 || (%1 >= 10 && %1 <= 14) || %1 = 17
 %else
        push dword 0
 %endif
        push dword %1
        jmp  isr
%endmacro
%assign i 0
%rep 32
        ISR i
 %assign i i+1
%endrep
%assign i 50h
%rep 8
        ISR i
 %assign i i+1
%endrep
%assign i 70h
%rep 8
        ISR i
 %assign i i+1
%endrep
isr:    pushad
        push ds
        push es
        push fs
        push gs
        mov  ax, 10h
        mov  ds, ax
        mov  es, ax
        cld
        mov  eax, esp
        call trap_
; Rueckkehr nach Ring 3 im Schutzmodus: IRETD laedt bei einem 16-Bit-Stapel nur SP, die obere Haelfte von ESP bliebe die des Kerns, und
; DOS-Extender rechnen mit dem ganzen ESP. Deshalb zuletzt auf einen Deskriptor (30h) umschalten, unter dem derselbe Stapel an
; einer Adresse mit der oberen Haelfte des Programms liegt.
isr_raus:
        test byte [esp+66], 2           ; V86: kein Fall dafuer
        jnz  isr_r1
        test byte [esp+60], 3
        jz   isr_r1
        mov  ecx, [esp+68]
        lea  edx, [esp+56]              ; dort steht ESP beim IRETD
        and  ecx, 0FFFF0000h
        movzx eax, dx
        or   ecx, eax
        mov  [espz], ecx
        sub  edx, ecx
        mov  [gdt+32h], dx
        shr  edx, 16
        mov  [gdt+34h], dl
        mov  [gdt+37h], dh
        pop  gs
        pop  fs
        pop  es
        pop  ds
        popad
        lss  esp, [cs:espz]
        iretd
isr_r1: pop  gs
        pop  fs
        pop  es
        pop  ds
        popad
        add  esp, 8
        iretd

; void v86_go(FRAME *f): V86-Aufgabe ab f laufen lassen, bis v86_exit() gerufen wird. Schachtelbar.
v86_go_:
        push ebx
        push ecx
        push edx
        push esi
        push edi
        push ebp
        push dword [_go_esp]
        push dword [_tss+4]
        mov  [_go_esp], esp
        sub  esp, 16                    ; Platz fuer die V86-Segmente, wenn ein Rahmen von Ring 3 nach V86 umgeschrieben wird
        mov  [_tss+4], esp
        mov  esp, eax
        jmp  isr_raus
; void k_wechsel(u32 *alt, u32 neu): Kernstapel wechseln (FADEN.C, d_faden legt den ersten so an). Interrupts sind gesperrt; Segmente sind im Kern immer gleich
k_wechsel_:
        push ebx
        push ecx
        push edx
        push esi
        push edi
        push ebp
        push dword 0
        mov  [eax], esp
        mov  esp, edx
        pop  eax
        pop  ebp
        pop  edi
        pop  esi
        pop  edx
        pop  ecx
        pop  ebx
        ret
k_ret_: mov  esp, eax                   ; void k_ret(FRAME *f): mit Rahmen f weiter, kehrt nicht zurueck
        jmp  isr_raus
v86_exit_:
        mov  esp, [_go_esp]
        pop  dword [_tss+4]
        pop  dword [_go_esp]
        pop  ebp
        pop  edi
        pop  esi
        pop  edx
        pop  ecx
        pop  ebx
        ret
dfein_: mov  eax, esp                   ; Vektor 8 ueber das Task-Gate, siehe doppelt()
        call doppelt_
k_trap_:
        mov  esp, eax                   ; void k_trap(FRAME *f): als waere der Interrupt in f gerade gekommen
        call trap_
        jmp  isr_raus
; int k_msr(u32 nr, u32 *wert): RDMSR; 0 = gibt es nicht, dann fuehrt trap() von _msr_f nach _msr_e
k_msr_: push ecx
        push ebx
        mov  ecx, eax
        mov  ebx, edx
_msr_f: db   0Fh, 32h
        mov  [ebx], eax
        mov  [ebx+4], edx
        mov  eax, 1
        jmp  short msr_r
_msr_e: xor  eax, eax
msr_r:  pop  ebx
        pop  ecx
        ret
; void k_nstapel(void (*f)(void)): f auf dem Stapel der Nacharbeit (ZEIT.C)
k_nstapel_:
        push ebp
        mov  ebp, esp
        mov  esp, nstapel_ende
        call eax
        mov  esp, ebp
        pop  ebp
        ret
; Huellen der Treiberdienste: In der Nacharbeit sind Interrupts offen, ein IRQ-Behandler kann denselben Dienst rufen. Jeder Dienst laeuft darum
; gesperrt; Flags und Ruecksprung stehen solange fest hier, die Parameter bleiben auf dem Stapel, wo der Dienst sie erwartet
%assign i 0
%rep HUELLEN
hu%+i:  mov  eax, [_hziel+i*4]
        jmp  huelle
 %assign i i+1
%endrep
huelle: pushfd
        cli
        pop  dword [hfl]
        pop  dword [_hret]
        call eax
        push dword [_hret]
        push dword [hfl]
        popfd
        ret
k_idle_: sti                            ; wartet auf den naechsten Interrupt, danach wieder gesperrt
        hlt
        cli
        ret

segment _DATA
align 8
_gdt:
gdt:    dq 0
        dq 00CF9A000000FFFFh            ; 08 Kern-Code
        dq 00CF92000000FFFFh            ; 10 Kern-Daten
g_tss:  dw 104 + 8192, 0                ; 18 TSS mit Port-Tabelle
        db 0, 89h, 0, 0
        dq 0                            ; 20 LDT des DPMI-Programms
        dq 0040FA00080003FFh            ; 28 Ring 3: HLT-Stuecke ab 800h (PSTUBS)
        dq 00CF92000000FFFFh            ; 30 Kernstapel, verschoben (isr_raus)
        dq 0                            ; 38 TSS fuer den Doppelfehler (KMAIN.C)
        dq 0000F2000400FFFFh            ; 40 BIOS-Daten, von vielen Programmen fest erwartet
gdt_e:
espz:   dd 0
        dw 30h
gdtr:   dw gdt_e - gdt - 1
        dd gdt
_huellen:
%assign i 0
%rep HUELLEN
        dd hu%+i
 %assign i i+1
%endrep
_isrtab:
%assign i 0
%rep 32
        dd isr%+i
 %assign i i+1
%endrep
%assign i 50h
%rep 8
        dd isr%+i
 %assign i i+1
%endrep
%assign i 70h
%rep 8
        dd isr%+i
 %assign i i+1
%endrep

segment _BSS
alignb 16
_go_esp: resd 1
alignb 16
_tss:   resb 104 + 8192 + 8
_hziel: resd HUELLEN
hfl:    resd 1
_hret:  resd 1                          ; KDRV.C: welcher Treiber ruft?
segment _STAPEL                         ; an der Seitengrenze, sonst gingen bis zu 8 KB verloren
_nstapel: resb 4096                     ; Schutzseite, dann der Stapel der Nacharbeit
        resb 8192
nstapel_ende:
_kstapel: resb 4096                     ; Schutzseite (KMAIN.C), dann der Kernstapel
        resb 32768
stapel_ende:
segment _BSS
