; RDTCP (RD2): Empfangsroutine (aus RD1 mod/pkt.asm) fuer den Packet-Treiber (wird vom Treiber gerufen)
; Ring (17.12.2026): bis NPAK Pakete dicht hintereinander in rx_buf, ein Paket nie ueber das Ende. rx_off[i] Ort, rx_len[i] != 0:
; Paket i voll. Wir schreiben bei rx_head/rx_pos, die C-Seite leert ab rx_tail (erst rx_tail weiter, dann rx_len = 0).
.8086
NPAK    equ 32
RING    equ 9216
SLOT    equ 1518
DGROUP  group _DATA, _BSS

PKT_TEXT segment word public 'CODE'
        assume cs:PKT_TEXT
        public _pk_recv
; Aufruf 1: AX=0, CX=Laenge -> ES:DI Puffer (0:0 = verwerfen)
; Aufruf 2: AX=1, Puffer gefuellt
_pk_recv proc far
        push ds
        push bx
        push dx
        mov  bx, DGROUP
        mov  ds, bx
        assume ds:DGROUP
        mov  bl, _rx_head
        xor  bh, bh
        or   ax, ax
        jnz  zwei
        cmp  cx, SLOT
        ja   weg
        cmp  cx, 14                 ; kein Ethernet-Kopf: weg (Laenge 0 wuerde den Ring blockieren)
        jb   weg
        shl  bx, 1
        cmp  word ptr _rx_len[bx], 0
        jne  weg                    ; alle NPAK belegt
        mov  dx, cx
        inc  dx
        and  dl, 0FEh               ; gerade Adressen
        xor  ax, ax
        mov  di, _rx_tail
        shl  di, 1
        cmp  word ptr _rx_len[di], 0
        je   da                     ; leer: vorn anfangen
        mov  di, _rx_off[di]        ; aeltestes Paket
        mov  ax, _rx_pos
        add  dx, ax                 ; Ende des neuen Pakets
        cmp  ax, di
        jbe  eng
        cmp  dx, RING
        jbe  da                     ; passt hinten
        sub  dx, ax
        xor  ax, ax                 ; sonst vorn, vor dem aeltesten
eng:    cmp  dx, di
        ja   weg
da:     mov  _rx_off[bx], ax
        mov  _rx_plen, cx
        add  ax, offset DGROUP:_rx_buf
        mov  di, ax
        mov  ax, ds
        mov  es, ax
        jmp  short raus
weg:    xor  di, di
        mov  es, di
        inc  word ptr _rx_drop
        jmp  short raus
zwei:   mov  ax, _rx_plen
        shl  bx, 1
        mov  _rx_len[bx], ax
        inc  ax
        and  al, 0FEh
        add  ax, _rx_off[bx]
        mov  _rx_pos, ax
        shr  bx, 1
        inc  bl
        and  bl, NPAK - 1
        mov  _rx_head, bl
raus:   pop  dx
        pop  bx
        pop  ds
        retf
_pk_recv endp
PKT_TEXT ends

_DATA   segment word public 'DATA'
_DATA   ends
_BSS    segment word public 'BSS'
_BSS    ends
        extrn _rx_buf:byte, _rx_len:word, _rx_off:word, _rx_pos:word, _rx_tail:word, _rx_head:byte, _rx_plen:word, _rx_drop:word
        end
