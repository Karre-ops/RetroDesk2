/* PCI.H - PCI-Konfigurationsraum lesen (24.12.2026). Nur ueber das PCI-BIOS (INT 1Ah B1xxh): sagt das BIOS, dass kein PCI da
 * ist, wird kein Port angefasst. Fuer RD2 ohne BIOS (docs/PLAN_V86.md) sind nur pci_da und pciw zu ersetzen.
 * ort = Bus << 8 | Geraet << 3 | Funktion.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
WORD pci_da(void);                                /* 0 = kein PCI, sonst letzter Bus + 1 */
#pragma aux pci_da = "push bp" "mov ax,0B101h" "xor cx,cx" "xor dx,dx" "xor di,di" "int 1Ah" "pop bp" "mov bx,0" "jc l1" "or ah,ah" "jnz l1" \
    "cmp dx,4350h" "jne l1" "mov bl,cl" "inc bx" "l1:" value [bx] modify [ax cx dx si di es]
WORD pciw(WORD ort, WORD reg);                    /* Wort lesen, 0xFFFF = nichts da */
#pragma aux pciw = "push bp" "mov ax,0B109h" "int 1Ah" "pop bp" "jc l3" "or ah,ah" "jz l4" "l3:" "mov cx,0FFFFh" "l4:" \
    parm [bx] [di] value [cx] modify [ax bx dx si di es]
/* Alle Geraete der Reihe nach, auch hinter Bruecken: ort = 0xFFFF und nb = pci_da() vorgeben; 0xFFFF = fertig. nb waechst mit jeder Bruecke. */
static WORD pci_nb; static BYTE pci_mf;
static WORD pci_weiter(WORD ort)
{
    WORD h, sb;
    for (;;) {
        if (ort == 0xFFFF) { ort = 0; pci_mf = 0; }
        else if ((ort & 7) == 7 || !pci_mf) { ort = (ort | 7) + 1; pci_mf = 0; if (!(ort & 0xFF)) if (ort >> 8 >= pci_nb || !ort) return 0xFFFF; }
        else ort++;
        h = pciw(ort, 0); if (h == 0xFFFF || !h) continue;      /* Funktion 0 fehlt: das ganze Geraet fehlt (pci_mf ist dann 0) */
        h = pciw(ort, 0x0E); if (!(ort & 7)) pci_mf = (BYTE)(h & 0x80);
        if ((h & 0x7F) == 1 && pciw(ort, 0x0A) == 0x0604) { sb = pciw(ort, 0x18) >> 8; if (sb >= pci_nb && sb < 64) pci_nb = sb + 1; }
        return ort;
    }
}
