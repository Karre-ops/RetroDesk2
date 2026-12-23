/* r3host.h - RD3D-Kern und Software-Treiber auf dem Entwicklungsrechner uebersetzen (test/rd3d.sh). GPL-2.0-or-later, (c) 2026 Karsten */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t BYTE; typedef uint16_t WORD; typedef uint32_t DWORD; typedef int HWND; typedef int HDC; typedef int HBMP;
typedef const char *LPCSTR;
#define FAR
#define __far
#define __int64 long long
typedef struct { WORD w, h, bpp, zeilenbytes; } SCREENINFO; typedef struct { WORD w, h; BYTE *pix; HBMP bmp; WORD streifen; } RDBUF;
#define SM_13H 1
#define RD_ERR_NOTSUP 1
#define RD_ERR_NOMEM 2
static WORD bmpk[4] = { 0, 0, 8, 0 };
extern int r3bloecke;                              /* wie RD32PRG.C: hoechstens 32 Bloecke je Programm */
static inline void *rd32_alloc(DWORD n) {
#ifdef R3POOL
    if (r3bloecke >= 32) return 0;
#endif
    r3bloecke++; return malloc(n); }
static inline void rd32_free(void *p) { if (p) r3bloecke--; free(p); }
static inline void SetLastError(WORD e) { (void)e; }
static inline void DbgPrint(const char *t) { puts(t); }
extern const char *r3maske;
static inline DWORD ProfileGetInt(const char *a, const char *b, const char *c, DWORD v) { (void)a; (void)b; (void)c; (void)v; return 0; }
static inline void ProfileGetStr(const char *a, const char *b, const char *c, const char *v, char *z, WORD n) { (void)a; (void)b; (void)n; strcpy(z, !strcmp(c, "3DMaske") ? r3maske : v); }
static inline int BufCreate(RDBUF *b, WORD w, WORD h) { b->pix = malloc(w * h); return 1; }
static inline void BufFree(RDBUF *b) { free(b->pix); }
static inline void BufShow(RDBUF *b, HDC d, short x, short y) { (void)b; (void)d; (void)x; (void)y; }
static inline HDC GetDC(HWND w) { (void)w; return 1; }
static inline void ReleaseDC(HWND w, HDC d) { (void)w; (void)d; }
static inline void *MemLock(HBMP b) { (void)b; return bmpk; }
static inline void MemUnlock(HBMP b) { (void)b; }
static inline int ScreenMode(WORD m, SCREENINFO *s) { (void)m; (void)s; return 0; }
static inline int ScreenModeVesa(WORD w, WORD h, WORD b, SCREENINFO *s) { (void)w; (void)h; (void)b; (void)s; return 0; }
static inline BYTE *ScreenPtr(void) { return 0; }
static inline void ScreenUpdate(void) { }
static inline void ScreenRestore(void) { }
static inline void ScreenPalette(WORD a, WORD n, const BYTE *p) { (void)a; (void)n; (void)p; }
