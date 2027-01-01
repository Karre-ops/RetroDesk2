/* SHELLX.C - selten gebrauchte Teile der Shell als verwerfbares Modul (Karsten, 30.10.2026):
 * das Info-Fenster (Eigenschaften und Suchen macht seit 17.12.2026 RDEIGEN.MOD). Die Shell laedt es bei Bedarf (ModLoad),
 * ruft eine Funktion und gibt es gleich wieder frei. Das Fenster zeichnet SHELL.EXE.
 * Die Texte stehen hier, nicht in SHELL.RC (22.12.2026): SHELL.EXE bleibt klein.
 * Alle Funktionen: WORD f(HINST inst, LPSTR a, LPSTR b, WORD w). */
#include "RD2.H"
static char *zahl(char *p, DWORD v) { char t[11]; short i = 0; do t[i++] = (char)('0' + v % 10); while (v /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }

/* 1: Text des Info-Fensters (a: short[2] Schirmbreite, -hoehe; b: Puffer, w Bytes). Das Fenster mit dem Logo zeigt die Shell.
 * Neu gegliedert 22.12.2026 (Karsten): CPU, FPU, Takt, RAM gesamt/frei, frei bis 640 KB, HDD gesamt/frei, Autor, GPL, eigenes Risiko. */
static LPCSTR nte(LPCSTR t, WORD i) { while (i-- && *t) while (*t++); return t; }   /* i-tes Wort aus "a\0b\0" */
static LPSTR ziel; static WORD zn, zmax;
static void aus(LPCSTR s) { while (*s && zn + 1 < zmax) ziel[zn++] = *s++; ziel[zn] = 0; }
static void zahlaus(DWORD v) { char t[11]; zahl(t, v); aus(t); }
static void gross(DWORD kb) { if (kb < 10240) { zahlaus(kb); aus(" KB"); } else { zahlaus(kb >> 10); aus(" MB"); } }
static const char txd[] =                         /* Festbreite: Werte ab Spalte 16 */
    "\n\nCPU:            \0" ", ca. \0" "\nFPU:            \0" "im Prozessor\0" "keine\0" "\nRAM gesamt:     \0" "\nRAM frei:       \0"
    "\n  bis 640 KB:   \0" "\nHDD gesamt:     \0" "\nHDD frei:       \0" "\nGrafik:         \0" "\nSound:          \0" "\nDOS:            \0"
    "\n\nErstellt von Karsten, (c) 2026\nFreie Software unter der GPL v2 oder sp\x84ter\nVerwendung auf eigenes Risiko,\nohne jede Gew\x84hrleistung\0";
static const char txe[] =
    "\n\nCPU:            \0" ", approx. \0" "\nFPU:            \0" "built into CPU\0" "none\0" "\nRAM total:      \0" "\nRAM free:       \0"
    "\n  below 640 KB: \0" "\nHDD total:      \0" "\nHDD free:       \0" "\nGraphics:       \0" "\nSound:          \0" "\nDOS:            \0"
    "\n\nCreated by Karsten, (c) 2026\nFree software under the GPL v2 or later\nUse at your own risk,\nwithout any warranty\0";
/* Oberer Speicher (UMB) in KB wie MEM: MCB-Kette ab A000h, ohne die gesperrten Bereiche "SC" */
static WORD umbkb(void)
{
    WORD s = 0, alt = 0, n, sum = 0; BYTE FAR *m;
    _asm {
        push es
        mov  ah, 52h
        int  21h
        mov  ax, es:[bx-2]
        mov  s, ax
        mov  ax, 5802h
        int  21h
        jc   ende
        xor  ah, ah
        mov  alt, ax
        mov  ax, 5803h
        mov  bx, 1
        int  21h
    ende:
        pop  es
    }
    for (n = 0; n < 1000; n++) {
        m = (BYTE FAR *)((DWORD)s << 16);
        if (m[0] != 'M' && m[0] != 'Z') break;
        if (s >= 0x9FFF && !(*(WORD FAR *)(m + 1) == 8 && m[8] == 'S' && m[9] == 'C')) sum += *(WORD FAR *)(m + 3) + 1;
        if (m[0] == 'Z') break;
        s += *(WORD FAR *)(m + 3) + 1;
    }
    _asm {
        mov  ax, 5803h
        mov  bx, alt
        int  21h
    }
    return (sum + 32) >> 6;
}
static WORD emsges(void)                          /* EMS gesamt in KB; nur rufen, wenn der Treiber da ist */
{
    WORD s = 0;
    _asm {
        mov  ah, 42h
        int  67h
        or   ah, ah
        jnz  ende
        mov  s, dx
    ende:
    }
    return s << 4;
}
static BYTE emsda(void)
{
    const char FAR *n = (const char FAR *)(((DWORD)*(WORD FAR *)0x0000019EUL << 16) | 10); WORD i;
    for (i = 0; i < 8; i++) if (n[i] != "EMMXXXX0"[i]) return 0;
    return 1;
}
static BYTE karte[20]; static DWORD weiter, xfrei;
static WORD e820(void)                            /* naechster Eintrag der Speicherkarte (ab 386): 1 = karte gefuellt */
{
    WORD ok = 0;
    _asm {
        push es
        push ds
        pop  es
        mov  di, offset karte
        db   66h, 0B8h, 20h, 0E8h, 0, 0           /* mov eax, E820h */
        db   66h
        mov  bx, word ptr weiter
        db   66h, 0B9h, 14h, 0, 0, 0              /* mov ecx, 20 */
        db   66h, 0BAh, 50h, 41h, 4Dh, 53h        /* mov edx, 'SMAP' */
        int  15h
        jc   ende
        db   66h, 3Dh, 50h, 41h, 4Dh, 53h         /* cmp eax, 'SMAP' */
        jne  ende
        db   66h
        mov  word ptr weiter, bx
        mov  ok, 1
    ende:
        pop  es
    }
    return ok;
}
static WORD alt15(WORD f, WORD *hoch)             /* INT 15h AX = E801h oder 8800h: KB ueber 1 MB; *hoch = 64-KB-Bloecke ueber 16 MB */
{
    WORD a = 0, b = 0;
    _asm {
        xor  bx, bx
        mov  ax, f
        int  15h
        jc   ende
        mov  a, ax
        mov  b, bx
    ende:
    }
    *hoch = b; return a;
}
static WORD cmos(void)                            /* KB ueber 1 MB laut Setup; hilft, wenn der XMS-Treiber INT 15h verdeckt */
{
    WORD v = 0;
    _asm {
        mov  al, 18h
        out  70h, al
        jmp  short l1
    l1: in   al, 71h
        mov  ah, al
        mov  al, 17h
        out  70h, al
        jmp  short l2
    l2: in   al, 71h
        mov  v, ax
    }
    return v;
}
static DWORD ram(WORD cpu, WORD konv)             /* eingebauter Speicher in KB */
{
    DWORD s = 0, k = 0; WORD h, n;
    if (cpu >= CPU_386) {
        weiter = 0;
        for (n = 0; n < 40 && e820(); n++) { if (karte[16] == 1) s += (*(DWORD *)&karte[8] >> 10) + (*(DWORD *)&karte[12] << 22); if (!weiter) break; }
        if (s > 1024) return s;
    }
    if (cpu < CPU_286) return konv;
    k = alt15(0xE801, &h); k += (DWORD)h << 6; if (k > 0x400000UL) k = 0;
    s = alt15(0x8800, &h); if (s > k) k = s;
    s = cmos(); if (s > k) k = s;
    return konv + k;
}
static WORD xms3(void)                            /* XMS 3.0, Funktion 88h: freier Speicher auch ueber 64 MB (ab 386) */
{
    WORD ok = 0;
    _asm {
        push es
        mov  ax, 4300h
        int  2Fh
        cmp  al, 80h
        jne  ende
        mov  ax, 4310h
        int  2Fh
        push es
        push bx
        mov  di, sp
        xor  bx, bx
        mov  ah, 88h
        call dword ptr ss:[di]
        add  sp, 4
        or   bl, bl
        jnz  ende
        db   66h
        mov  word ptr xfrei, dx
        mov  ok, 1
    ende:
        pop  es
    }
    return ok;
}
/* CPU-Takt in 0,1 MHz gegen Kanal 2 des Zeitgebers (1,193182 MHz, Lautsprecher aus). Pentium: Taktzaehler, genau. Sonst 50 mal AAM
   je Durchlauf, dessen Takte je CPU bekannt sind (83, 15..19) - ein Naeherungswert, Wartezustaende zaehlen kaum. */
static WORD lauf(WORD n, WORD tsc, DWORD *takte)  /* n Durchlaeufe; liefert Zeitgeberschritte */
{
    WORD c = 0, p, lo = 0, hi = 0;
    _asm {
        pushf
        cli
        in   al, 61h
        mov  p, ax
        and  al, 0FCh
        or   al, 1
        out  61h, al
        mov  al, 0B0h
        out  43h, al
        mov  al, 0FFh
        out  42h, al
        jmp  short l1
    l1: out  42h, al
        cmp  tsc, 0
        je   l2
        db   0Fh, 31h                             /* rdtsc */
        mov  lo, ax
        db   66h, 0C1h, 0E8h, 10h                 /* shr eax, 16 */
        mov  hi, ax
    l2: mov  cx, n
    l3:
        db   0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah
        db   0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah
        db   0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah
        db   0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah
        db   0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah, 0D4h, 0Ah
        dec  cx
        jz   l4
        jmp  l3
    l4: cmp  tsc, 0
        je   l5
        db   0Fh, 31h
        sub  ax, lo
        mov  lo, ax
        pushf
        db   66h, 0C1h, 0E8h, 10h
        popf
        sbb  ax, hi
        mov  hi, ax
    l5: mov  al, 80h
        out  43h, al
        in   al, 42h
        mov  ah, al
        in   al, 42h
        xchg al, ah
        mov  c, ax
        mov  ax, p
        out  61h, al
        popf
    }
    *takte = MAKELONG(lo, hi); return (WORD)(0xFFFF - c);
}
static WORD takt(WORD cpu)
{
    static const BYTE t[] = { 83, 83, 15, 19, 16, 17, 15, 18 }; WORD n, d, tsc = 0; DWORD k;
    if (cpu > CPU_486) _asm {                     /* CPUID 1: Bit 4 = Taktzaehler */
        push bx
        db   66h, 0B8h, 1, 0, 0, 0
        db   0Fh, 0A2h
        and  dx, 10h
        mov  tsc, dx
        pop  bx
    }
    for (n = 1; (d = lauf(n, tsc, &k)) < 8000 && n < 0x4000; n <<= 1) ;
    if (!d) return 0;
    if (!tsc) k = (DWORD)n * (50 * t[cpu > 7 ? 7 : cpu]);
    return (WORD)(k / 100 * 1193 / d);
}
WORD RDEXPORT ShxInfo(HINST inst, LPSTR a, LPSTR b, WORD w)
{
    static const char cpu[] = "8088\0" "8086\0" "NEC V20\0" "80186\0" "80286\0" "80386\0" "80486\0" "Pentium\0";
    static const char gfx[] = "?\0" "CGA\0" "Hercules\0" "VGA mono\0" "EGA\0" "VGA\0" "VESA\0" "EGA 320\0" "EGA mono\0" "EGA 4\0" "VGA 4\0" "EGA 200\0" "VESA 16\0" "MCGA\0" "VESA 800\0" "VESA 1024\0" "CGA 4\0";
    static RDSYSDATA sd; static DRIVEINFO di; SYSINFO si; WORD v = KernVersion(), i; short FAR *wh = (short FAR *)a; DWORD kb, hg = 0, hf = 0; LPCSTR t;
    (void)inst; ziel = b; zmax = w; zn = 0;
    CursorBusy(TRUE);                             /* freier Platz grosser Platten dauert */
    KernInfo(&si); t = si.sprache == RD_LANG_EN ? txe : txd;
    aus("RetroDesk " RD2_FASSUNG " (API "); zahlaus(v >> 8); aus("."); zahlaus(v & 0xFF); aus(")");
    aus(t); aus(nte(cpu, si.cpu));
    if ((i = takt(si.cpu)) != 0) { aus(nte(t, 1)); if (i >= 1000) i += 5; zahlaus(i / 10); if (i < 1000) { aus(si.sprache == RD_LANG_EN ? "." : ","); zahlaus(i % 10); } aus(" MHz"); }
    aus(nte(t, 2)); if (!si.fpu) aus(nte(t, 4)); else if (si.cpu >= CPU_486) aus(nte(t, 3)); else zahlaus(si.fpu == 87 ? 8087 : 80000UL + si.fpu);
    aus(nte(t, 5)); kb = ram(si.cpu, si.kb_konv);
    v = umbkb(); kb += v;
    if (kb < 1024) { zahlaus(kb); aus(" KB"); } else { zahlaus((kb + 1023) >> 10); aus(" MB"); }
    if (v) { aus(" (UMB "); zahlaus(v); aus(" KB)"); }
    sd.groesse = sizeof sd; sd.kb_xms = 0; SysInfo(&sd); kb = si.cpu >= CPU_386 && xms3() ? xfrei : sd.kb_xms;
    v = (WORD)(MemAvail(MEMA_KONV) >> 10);
    aus(nte(t, 6)); gross(kb + v); aus(nte(t, 7)); zahlaus(v); aus(" KB");
    if (emsda()) { aus(si.sprache == RD_LANG_EN ? "\nEMS free:       " : "\nEMS frei:       "); zahlaus(sd.kb_ems); aus(si.sprache == RD_LANG_EN ? " of " : " von "); zahlaus(emsges()); aus(" KB"); }
    for (i = 3; i <= 26; i++) if (!DriveInfo(i | DI_NURTYP, &di) && di.typ == DT_HARD && !(di.flags & DI_PHANTOM) && !DriveInfo(i, &di)) { hg += di.gesamt >> 10; hf += di.frei >> 10; }
    aus(nte(t, 8)); if (hg) { gross(hg); aus(nte(t, 9)); gross(hf); } else aus(nte(t, 4));
    {   HDC d = GetDC(0); WORD g = (WORD)GetCaps(d, CAPS_GFX);   /* laufende Grafikart (RDGDI); keine GfxList-Tabelle auf dem Stapel (408 Bytes, ueberlief ihn: Reste nach Info) */
        ReleaseDC(0, d); if (!g) g = si.grafik;
        aus(nte(t, 10)); aus(g == GFX_KARTE ? "Karte" : nte(gfx, g <= GFX_CGA4 ? g : 0)); }
    aus(" "); zahlaus(wh[0]); aus("x"); zahlaus(wh[1]);
    {   WORD sc = SndCaps();                      /* geladener Klangtreiber (RDSND), SYSINFO kennt ihn nicht */
        aus(nte(t, 11)); aus(sc & SC_OPL3 ? "Sound Blaster/OPL3" : sc & SC_OPL2 ? "AdLib" : sc & SC_SPEAKER ? "PC-Speaker" : sc ? "Sound Blaster" : nte(t, 4)); }
    aus(nte(t, 12)); zahlaus(si.dos >> 8); aus("."); if ((si.dos & 0xFF) < 10) aus("0"); zahlaus(si.dos & 0xFF);
    aus(nte(t, 13) + emsda());        /* mit EMS-Zeile eine Leerzeile weniger, sonst fehlt unten eine Zeile */                              /* Autor, Lizenz (GPL v2 Abschnitt 2 c), eigenes Risiko */
    CursorBusy(FALSE);
    return 0;
}

static struct { WORD n; FARPROC f[1]; } ex = { 1, { (FARPROC)ShxInfo } };
void FAR * RDAPI RdModInit(void) { return &ex; }
