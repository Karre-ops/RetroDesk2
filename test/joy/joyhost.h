/* joyhost.h - Ersatz fuer RD2.H und den Gameport, damit sdk/JOY.C auf dem Entwicklungsrechner laeuft (test/joy_kern.c) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t BYTE; typedef uint16_t WORD; typedef uint32_t DWORD; typedef const char *LPCSTR;
#define FAR
#define RDAPI
#define RD_ERR_NOTSUP 8
#define RD_ERR_BUSY 14
#define short int16_t
typedef struct { short x, y; WORD tasten; } JOYSTATE;
typedef struct { WORD art, achsen; short x, y, ruder, schub; WORD hut, tasten, roh[4]; } JOYEX;
#define JA_ANALOG 1
#define JA_3DPRO  2
#define JA_PREC   3
#define JA_FFPRO  4
#define JX_X 1
#define JX_Y 2
#define JX_RUDER 4
#define JX_SCHUB 8
#define JX_HUT 16
typedef struct { char home[66]; } SYSINFO;
BYTE sim_lies(void); void sim_start(void); WORD pit(void); DWORD TaktCount(void);
void sim_if(int an);
#define LIES()  sim_lies()
#define START() sim_start()
#define _disable() sim_if(0)
#define _enable()  sim_if(1)
static void SetLastError(WORD e) { (void)e; }
static void KernInfo(SYSINFO *si) { strcpy(si->home, "C:\\RD2"); }
extern const char *sim_ini[5];                    /* Vier, A0..A3 */
static int ProfileGetInt(LPCSTR f, LPCSTR s, LPCSTR k, int d) { (void)f; (void)s; (void)k; return sim_ini[0] ? sim_ini[0][0] - '0' : d; }
static void ProfileGetStr(LPCSTR f, LPCSTR s, LPCSTR k, LPCSTR d, char *b, WORD n)
{ const char *v = sim_ini[1 + k[1] - '0']; (void)s; if (strcmp(f, "C:\\RD2\\RD2.INI")) printf("falscher Pfad %s\n", f); snprintf(b, n, "%s", v ? v : d); }
