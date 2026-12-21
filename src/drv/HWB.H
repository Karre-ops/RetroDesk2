/* HWB.H - Hardwarebeschreibung eines Treibers (docs/HARDWARE.md, H3, 21.12.2026)
 * Steht am Ende des Treibers statt der Ausfuhrtabelle:
 *     HWB(HB_GRAFIK, HE_SICHER, 0, NAME, "System", "Grafik", "VGA16", d_pruefe, HV_VGA, 0, 0)
 * Die letzten drei sind die Bedingung fuer TREIBER.LST (bed, bed1, bed2; tools/mktlst.py liest sie aus dem Treiber).
 * ModProc(m, 1) ist wie bisher DrvTab, ModProc(m, 2) ist HwBeschr: der Aufruf liefert den Zeiger auf HWBESCHR. */
#define HWB(hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, hv1_, hv2_) \
    static HWBESCHR hwb = { { 'R', 'D', 'H', 'W' }, 0x0101, hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, 0, hv1_, hv2_ }; \
    FARPROC RDEXPORT HwBeschr(void) { return (FARPROC)(void FAR *)&hwb; } \
    static struct { WORD n; FARPROC f[2]; } ex = { 2, { (FARPROC)DrvTab, (FARPROC)HwBeschr } }; \
    void FAR * RDAPI RdModInit(void) { return &ex; }
/* Grafik: init(0) erkennt ohne Nebenwirkung; altmodus bleibt, falls derselbe Treiber gerade laeuft */
#define HWB_GRAFIK_PRUEFE \
    static WORD RDEXPORT d_pruefe(char FAR *t, WORD n) { BYTE a = altmodus; WORD r = d_init(0); altmodus = a; if (n) *t = 0; return r; }
