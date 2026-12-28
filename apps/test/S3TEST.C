/* S3TEST.C - Prueft S3.DRV (T6, 22.12.2026, test/s3.sh): zeichnet sechs Bilder mit festem Zufall ueber RDGDI und legt den
 * Bildspeicher (Bank ueber CR6A) als BILD1.BIN .. BILD6.BIN ab. test/s3.sh laesst das einmal in Software
 * (Beschleunigung=0) und einmal mit dem Chip laufen; die Dateien muessen gleich sein. Meldet Zeit je Bild und die
 * Register des Zeigers in Hardware (Datei ZEIGER.BIN: Form aus dem letzten KB). */
#include <conio.h>
#include <string.h>
#include "RD2.H"
#pragma intrinsic(inp, outp, outpw)

static HDC dc; static short W, H; static WORD bpp; static RECT r; static DWORD saat = 4711;
static BYTE buf[4096];
static WORD zuf(WORD n) { saat = saat * 1103515245UL + 12345; return (WORD)((saat >> 16) & 0x7FFF) % n; }
static COLOR farbe(void) { static const BYTE s[4] = { 0, 85, 170, 255 }; return RGB(s[zuf(4)], s[zuf(4)], s[zuf(4)]); }
static void recht(WORD mb, WORD mh)
{
    r.l = (short)zuf(W); r.t = (short)zuf(H); r.r = (short)(r.l + 1 + zuf(mb)); r.b = (short)(r.t + 1 + zuf(mh));
    if (r.r > W) r.r = W;
    if (r.b > H) r.b = H;
}
static BYTE cr(BYTE i) { outp(0x3D4, i); return (BYTE)inp(0x3D5); }
static void bank(BYTE n) { outpw(0x3D4, 0x6A | (WORD)n << 8); }
static void ablegen(char *name, DWORD o, DWORD n)
{
    short f; WORD k; BYTE b;
    GetPixel(dc, 0, 0);                            /* RDFB wartet dabei auf den Chip */
    f = FileCreate(name, 0); if (f < 0) { DbgPrint("S3TEST: Datei geht nicht"); return; }
    b = cr(0x6A);
    while (n) {
        k = n > sizeof buf ? sizeof buf : (WORD)n;
        bank((BYTE)(o >> 16)); _fmemcpy(buf, (void FAR *)(0xA0000000UL + (WORD)o), k); bank(b);
        FileWrite(f, buf, k); o += k; n -= k;
    }
    FileClose(f);
}
static void ende(WORD nr, DWORD t0)
{
    static char n[] = "BILD0.BIN";
    GetPixel(dc, 0, 0); DbgHex("S3TEST: Zeit ms", TickCount() - t0);
    n[4] = (char)('0' + nr); ablegen(n, 0, (DWORD)W * (bpp / 8) * H);
}
static void rechtecke(WORD n)
{
    static const WORD rop[8] = { ROP_COPY, ROP_COPY, ROP_COPY, ROP_COPY, ROP_COPY, ROP_XOR, ROP_OR, ROP_AND }; WORD i;
    for (i = 0; i < n; i++) {
        recht(200, 120); SetBkColor(dc, farbe()); SetBrush(dc, farbe(), zuf(5)); SetRop(dc, rop[zuf(8)]);
        FillRect(dc, &r); SetRop(dc, ROP_COPY);
        if (!(i & 7)) { recht(150, 60); InvertRect(dc, &r); }
    }
}
static void grund(void) { SetBrush(dc, RGB(0, 128, 128), PAT_SOLID); r.l = r.t = 0; r.r = W; r.b = H; FillRect(dc, &r); }

short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static char tx[] = "RetroDesk 2 zeichnet Text mit dem Chip, 0123456789 abcdefghijklmnopqrstuvwxyz"; static char d[] = "ZEIGER.BIN";
    static const WORD rop[5] = { ROP_COPY, ROP_XOR, ROP_OR, ROP_AND, ROP_COPY };
    HBMP bm; HDC bd; WORD i, k; DWORD t0; BYTE rg[12];
    (void)inst; (void)cmd; (void)show;
    if (!(dc = GetDC(0))) return 1;
    W = GetCaps(dc, CAPS_W); H = GetCaps(dc, CAPS_H); bpp = (WORD)GetCaps(dc, CAPS_BPP);
    DbgHex("S3TEST: Breite", W); DbgHex("S3TEST: Bit", bpp);
    /* 0: Zeiger (nur wenn eine Maus da ist) */
    for (i = 0; i < 11; i++) { rg[i] = cr((BYTE)(0x45 + i)); if (i != 5 && i != 6) DbgHex("S3TEST: CR45+", (DWORD)i << 8 | rg[i]); }
    { static const WORD mb[8] = { 4096, 0, 3072, 8192, 2048, 6144, 1024, 512 }; k = mb[cr(0x36) >> 5] - 1; }   /* letztes KB (CR4C/4D liest DOSBox nicht zurueck) */
    if (rg[0] & 1) {                               /* das BIOS kann weniger Speicher melden: Form von oben suchen */
        BYTE b = cr(0x6A);
        for (i = 0; k; k--) { WORD FAR *p = (WORD FAR *)(0xA0000000UL + ((k & 63) << 10)); bank((BYTE)(k >> 6)); if ((p[0] == 0xFF7F || p[0] == 0x0300) && !p[1] && p[2] == 0xFFFF && !p[3]) break; }   /* Pfeil oder Sanduhr */
        bank(b); DbgHex("S3TEST: Zeigerform bei KB", k);
        ablegen(d, (DWORD)k << 10, 1024);
    }
    /* 1: Rechtecke, Muster, Verknuepfungen, Umkehren */
    t0 = TickCount(); grund(); rechtecke(300); ende(1, t0);
    /* 2: Text deckend und durchsichtig, abgeschnitten, umgekehrt */
    t0 = TickCount();
    for (i = 0; i < 200; i++) {
        SetTextColor(dc, farbe()); SetBkColor(dc, farbe()); SetBkMode(dc, (i & 1) ? BK_OPAQUE : BK_TRANSPARENT);
        k = zuf(60); recht(300, 40); if (!(i & 3)) SetClip(dc, &r);
        SetRop(dc, i % 7 == 3 ? ROP_XOR : ROP_COPY);
        TextOut(dc, r.l, r.t, tx + k, (short)(1 + zuf((WORD)(sizeof tx - 1 - k)))); SetClip(dc, 0); SetRop(dc, ROP_COPY);
    }
    ende(2, t0);
    /* 3: 1-Bit-Bitmap mit allen Verknuepfungen, jede Lage im Byte */
    t0 = TickCount();
    if ((bm = BmpCreate(77, 41, 1)) != 0 && (bd = BmpDC(bm)) != 0) {
        SetBrush(bd, C_WHITE, PAT_SOLID); r.l = r.t = 0; r.r = 77; r.b = 41; FillRect(bd, &r);
        SetPen(bd, C_BLACK); Frame(bd, &r); SetBrush(bd, C_BLACK, PAT_GRAY50); r.l = 9; r.t = 5; r.r = 60; r.b = 33; Ellipse(bd, &r, 1); Line(bd, 0, 0, 76, 40);
        for (i = 0; i < 200; i++) {
            SetTextColor(dc, farbe()); SetBkColor(dc, farbe());
            BitBlt(dc, (short)(zuf(W) - 20), (short)(zuf(H) - 10), (short)(1 + zuf(77)), (short)(1 + zuf(41)), bd, (short)zuf(9), (short)zuf(9), rop[zuf(5)]);
        }
        DCFree(bd); BmpFree(bm);
    }
    ende(3, t0);
    /* 4: Schirm auf Schirm, jede Richtung, meist ueberlappend */
    t0 = TickCount();
    for (i = 0; i < 80; i++) {
        short b = (short)(20 + zuf(300)), h = (short)(20 + zuf(200)), x = (short)(40 + zuf(W - b - 80)), y = (short)(40 + zuf(H - h - 80));
        short dx = (short)(x + zuf(80) - 40), dy = (short)(y + zuf(80) - 40);
        if (i % 4 == 1) dy = y; else if (i % 4 == 2) dx = x;   /* rein waagrecht (Reihenfolge der Punkte zaehlt), rein senkrecht */
        BitBlt(dc, dx, dy, b, h, dc, x, y, ROP_COPY);
    }
    ende(4, t0);
    /* 5: Chip und Software im Wechsel: Linien, Punkte, Ellipsen, Symbole ueber Flaechen */
    t0 = TickCount(); grund();
    for (i = 0; i < 80; i++) {
        SetPen(dc, farbe()); SetBrush(dc, farbe(), PAT_SOLID); recht(120, 90);
        if (i % 4 == 0) FillRect(dc, &r); else if (i % 4 == 1) Ellipse(dc, &r, 1); else if (i % 4 == 2) RoundRect(dc, &r, 8, 1); else Line(dc, r.l, r.t, r.r, r.b);
        for (k = 0; k < 20; k++) Pixel(dc, (short)(r.l + k), r.t, RGB(255, 255, 0));
        IconDraw(dc, r.l, r.t, 0, 1);
    }
    ende(5, t0);
    /* 6: Ablage im unsichtbaren Bildspeicher: retten, uebermalen, in Teilen zurueck; muss wieder Bild 5 sein */
    t0 = TickCount();
    for (i = 0; i < 10; i++) {
        short b = (short)(100 + zuf(200)), h = (short)(50 + zuf(150)), x = (short)zuf(W - b), y = (short)zuf(H - h);
        if ((bm = BmpCreate((WORD)b, (WORD)h, BMP_ROH | BMP_NURVR)) == 0) { DbgPrint("S3TEST: keine Ablage"); break; }
        if ((bd = BmpDC(bm)) != 0) {
            BitBlt(bd, 0, 0, b, h, dc, x, y, ROP_COPY);
            SetBrush(dc, farbe(), PAT_HATCH); r.l = x; r.t = y; r.r = (short)(x + b); r.b = (short)(y + h); FillRect(dc, &r);
            BitBlt(dc, x, y, 33, h, bd, 0, 0, ROP_COPY); BitBlt(dc, (short)(x + 33), y, (short)(b - 33), h, bd, 33, 0, ROP_COPY);
            DCFree(bd);
        }
        BmpFree(bm);
    }
    ende(6, t0);
    DbgHex("S3TEST: Zeiger nach dem Zeichnen", cr(0x45) & 1);   /* wurde ueberall uebermalt, ohne auf Eingaben zu warten: im Chip bleibt er an */
    ReleaseDC(0, dc); DbgPrint("S3TEST: fertig");
    return 0;
}
