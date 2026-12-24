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
/* Mit Kennungen (ModProc(m, 3) = HwKenn, 24.12.2026), davor die Tabelle:
 *     HWK_ANF(2) HWK_PCI(0x5333, 0x5631, HT_EMULATOR), HWK_PCI(0x5333, 0x883D, HT_EMULATOR) HWK_ENDE
 *     HWB3(... wie HWB ...) */
#define HWK_ANF(n_) static struct { char sig[4]; WORD version, groesse; BYTE n, frei; HWID id[n_]; } hwk = { { 'R', 'D', 'K', 'N' }, 0x0100, 10, n_, 0, {
#define HWK_PCI(h_, g_, st_) { HK_PCI, st_, h_, g_, HK_ALLE, HK_ALLE, HK_ALLE }
#define HWK_PNP(a_, b_, c_, g_, st_) { HK_PNP, st_, HK_EISA(a_, b_, c_), g_, HK_ALLE, HK_ALLE, HK_ALLE }   /* eigene oder kompatible Kennung */
#define HWK_ENDE } };
#define HWB3(hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, hv1_, hv2_) \
    static HWBESCHR hwb = { { 'R', 'D', 'H', 'W' }, 0x0101, hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, 0, hv1_, hv2_ }; \
    FARPROC RDEXPORT HwBeschr(void) { return (FARPROC)(void FAR *)&hwb; } \
    FARPROC RDEXPORT HwKenn(void) { return (FARPROC)(void FAR *)&hwk; } \
    static struct { WORD n; FARPROC f[3]; } ex = { 3, { (FARPROC)DrvTab, (FARPROC)HwBeschr, (FARPROC)HwKenn } }; \
    void FAR * RDAPI RdModInit(void) { return &ex; }
/* Dazu die Dienste von RDTREIB.MOD: der Treiber hat WORD RDEXPORT DrvDienst(const RDDIENST FAR *d), ModProc(m, 4) */
#define HWB4(hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, hv1_, hv2_) \
    static HWBESCHR hwb = { { 'R', 'D', 'H', 'W' }, 0x0101, hb_, he_, hf_, hn_, ha_, hs_, hw_, hp_, hv_, 0, hv1_, hv2_ }; \
    FARPROC RDEXPORT HwBeschr(void) { return (FARPROC)(void FAR *)&hwb; } \
    FARPROC RDEXPORT HwKenn(void) { return (FARPROC)(void FAR *)&hwk; } \
    static struct { WORD n; FARPROC f[4]; } ex = { 4, { (FARPROC)DrvTab, (FARPROC)HwBeschr, (FARPROC)HwKenn, (FARPROC)DrvDienst } }; \
    void FAR * RDAPI RdModInit(void) { return &ex; }
/* Grafik: init(0) erkennt ohne Nebenwirkung; altmodus bleibt, falls derselbe Treiber gerade laeuft */
#define HWB_GRAFIK_PRUEFE \
    static WORD RDEXPORT d_pruefe(char FAR *t, WORD n) { BYTE a = altmodus; WORD r = d_init(0); altmodus = a; if (n) *t = 0; return r; }
