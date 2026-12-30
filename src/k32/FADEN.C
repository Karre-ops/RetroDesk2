/* FADEN.C - Faeden des Kerns, Warten und Wecken, Sperren (docs/KERN32.md, Etappe A3c)
 *
 * Die DOS-Maschine (alles, was ein Programm ausgeloest hat) laeuft auf dem Kernstapel. Ein Faden ist Kernarbeit mit eigenem Stapel, die warten darf, ohne
 * dass das Programm steht. Es wird nie zwangsweise umgeschaltet: ein Faden laeuft, bis er wartet, abgibt oder endet, und die DOS-Maschine gibt nur an festen
 * Stellen ab: im Leerlauf (v86_wait), waehrend ein Treiber wartet (v86_luft) und auf dem Weg zurueck ins Programm (trap), wenn dessen Interrupts offen sind.
 * An allen drei Stellen sind Speicherverwaltung und Dateisystem nicht mitten in einer Aenderung, oder der Faden darf sie nicht benutzen.
 * Ein Faden ruft kein BIOS und kein DOS, baut also nie eine V86-Ebene auf: tss.esp0 und go_esp gehoeren weiter der DOS-Maschine, ein Programmende trifft ihn nicht.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "K.H"
#include "RD2K32.H"
int zeit_an(KZEIT *z, u32 ms); int zeit_weg(KZEIT *z);
u32 k_sperre(void); void k_wieder(u32 fl); void k_offen(void); void k_zugesperrt(void);
#pragma aux k_sperre = "pushfd" "cli" "pop eax" value [eax];
#pragma aux k_wieder = "push eax" "popfd" parm [eax];
#pragma aux k_offen = "sti";
#pragma aux k_zugesperrt = "cli";
extern void k_wechsel(u32 *alt, u32 neu);         /* ENTRY.ASM: Register und Stapel; Interrupts gesperrt */
#define FSEITEN 3                                 /* Schutzseite, dann 8 KB Stapel; oben darin FADEN */
enum { BEREIT = 1, ABGEGEBEN, WARTET, ZUENDE };   /* ABGEGEBEN: erst nach dem naechsten Interrupt oder im Leerlauf wieder */
typedef struct FADEN_ { struct FADEN_ *nx; u32 esp; volatile u32 zust; KWARTE *auf; KTAKT f; void *g; u32 kenn; u8 *block; KZEIT z; char name[16]; } FADEN;
static FADEN *fk, *ich; static u32 haupt;         /* ich: laufender Faden, 0 = DOS-Maschine; haupt: deren Stapel */
u8 faden_reif;                                    /* mindestens einer ist BEREIT */

int faden_ich(void) { return ich && !k_halt; }    /* nach einem Kernfehler rechnet nur noch panik(), auf dem Stapel, auf dem es gerade steht */
const char *faden_name(void) { return ich ? ich->name : 0; }
const void *faden_wer(void) { return ich; }
int faden_kenn(void) { return ich ? (int)ich->kenn : 0; }   /* Treiber, dem der laufende Faden gehoert */
static void schutz(FADEN *t, int an) { u32 p = V2P(t->block); ((u32 *)P2V(((u32 *)P2V(k_cr3()))[0x300 + (p >> 22)] & ~4095UL))[p >> 12 & 1023] = an ? 0 : p | 3; k_flush(); }
const char *faden_stapel(u32 a) { FADEN *t; for (t = fk; t; t = t->nx) if (a - (u32)t->block < 4096) return t->name; return 0; }   /* Zugriff in eine Schutzseite? */
static void weg(void) { FADEN *t = ich; ich = 0; k_wechsel(&t->esp, haupt); }   /* zurueck zur DOS-Maschine */
static void anfang(void) { k_offen(); ich->f(ich->g); k_zugesperrt(); if (zeit_halt()) kprintf("K32: Faden %s endet mit nachhalt(1)\n", ich->name); ich->zust = ZUENDE; weg(); }
static void loese(FADEN *t) { FADEN **p; for (p = &fk; *p && *p != t; p = &(*p)->nx) ; if (*p) *p = t->nx; zeit_weg(&t->z); schutz(t, 0); }
int faden_lauf(void)                              /* aus der DOS-Maschine, Interrupts gesperrt: jeder, der kann, einmal. 1 = es wartet noch einer auf Rechenzeit */
{
    FADEN *t, *n; int r = 0; if (tr_offen) tr_nach(); if (!fk || ich || imirq || k_halt) return 0;
    for (t = fk; t; t = t->nx) if (t->zust == ABGEGEBEN) t->zust = BEREIT;
    for (t = fk; t; t = n) {
        if (t->zust == BEREIT) { u32 us = k_pruef ? k_us() : 0, f = (u32)t->f; ich = t; k_wechsel(&haupt, t->esp); if (k_pruef) pruef_dauer("Faden", f, k_us() - us, 20000); }
        n = t->nx; if (t->zust == ZUENDE) { loese(t); kb_free1(V2P(t->block)); }
    }
    faden_reif = 0; for (t = fk; t; t = t->nx) if (t->zust == BEREIT) faden_reif = r = 1; else if (t->zust == ABGEGEBEN) r = 1;
    return r;
}
void faden_irq(void) { FADEN *t; if (tr_offen && tr_faellig()) faden_reif = 1; for (t = fk; t; t = t->nx) if (t->zust == ABGEGEBEN) { faden_reif = 1; return; } }   /* ein Interrupt kam: wer abgegeben hat, ist wieder dran */
int faden_treiber(u16 w)                          /* ein Treiber geht: seine Faeden enden sofort; liefert, wie viele das waren */
{
    FADEN *t, *n; int k = 0; for (t = fk; t; t = n) { n = t->nx; if (t->kenn == w && t != ich) { loese(t); kb_free1(V2P(t->block)); k++; } } return k;
}
static void __cdecl um(void *g) { FADEN *t = (FADEN *)g; if (t->zust == WARTET) { t->zust = BEREIT; faden_reif = 1; } }   /* Frist abgelaufen (Nacharbeit) */

/* ---- Dienste ---- */
int faden_neu(KTAKT f, void *g, const char *name, u16 w)   /* w: wem er gehoert, 0 = Kern */
{
    u32 fl = k_sperre(), *s, i; u8 *b; FADEN *t, **p; if (!f || imirq || !(b = (u8 *)kdrv_hol(FSEITEN * 4096, w))) { k_wieder(fl); return 1; }
    t = (FADEN *)(b + FSEITEN * 4096 - ((sizeof(FADEN) + 15) & ~15UL)); t->block = b; t->f = f; t->g = g; t->kenn = w; t->z.f = um; t->z.g = t;
    for (i = 0; i < 15 && name && name[i]; i++) t->name[i] = name[i];
    s = (u32 *)t; *--s = 0; *--s = (u32)anfang; for (i = 0; i < 7; i++) *--s = 0; t->esp = (u32)s;   /* wie k_wechsel ihn hinterlaesst */
    schutz(t, 1); for (p = &fk; *p; p = &(*p)->nx) ; *p = t; t->zust = BEREIT; faden_reif = 1; k_wieder(fl); return 0;
}
static int __cdecl d_faden(KTAKT f, void *g, const char *name) { if (SOLL("faden")) return 1; return faden_neu(f, g, name, tr_wer((u32)f)); }
void __cdecl faden_ab(void) { u32 fl = k_sperre(); if (faden_ich()) { ich->zust = ABGEGEBEN; weg(); } k_wieder(fl); }
void __cdecl faden_wecke(KWARTE *w)
{
    FADEN *t; u32 fl = k_sperre(); w->n++; for (t = fk; t; t = t->nx) if (t->zust == WARTET && t->auf == w) { t->zust = BEREIT; faden_reif = 1; } k_wieder(fl);   /* alle: wer zuerst kommt, nimmt es */
}
int __cdecl faden_harre(KWARTE *w, u32 ms)        /* pruefen und schlafen legen ist eins: dazwischen kommt kein wecke() */
{
    u32 fl = k_sperre(), t0, a; int r = 0;
    if (w->n) { w->n--; k_wieder(fl); return 1; } if (imirq || !ms) { if (imirq && ms) kprintf("K32: harre() im Interrupt oder in der Nacharbeit ist verboten\n"); k_wieder(fl); return 0; }
    if (!faden_ich()) { if (kdrv_warteauf(&w->n, ms) && w->n) { w->n--; r = 1; } k_wieder(fl); return r; }
    t0 = k_ms(); for (;;) {
        if (w->n) { w->n--; r = 1; break; } a = k_ms() - t0; if (ms != KW_IMMER && a >= ms) break;
        ich->auf = w; if (ms != KW_IMMER) zeit_an(&ich->z, ms - a > 0x3FFFFFFFUL ? 0x3FFFFFFFUL : ms - a); ich->zust = WARTET; weg();
    }
    zeit_weg(&ich->z); ich->auf = 0; k_wieder(fl); return r;
}
/* Sperre: gehoert dem Faden oder der DOS-Maschine. Wer sie schon hat, bekommt sie kein zweites Mal, auch nicht aus einem Behandler, der waehrend luft() obenauf laeuft:
 * er bekaeme sie nie, denn der Besitzer liegt unter ihm */
static int __cdecl d_sperr(KSPERRE *s, u32 ms)
{
    u32 fl = k_sperre(), t0 = 0, a = 0; int r = 0; void *w = ich ? (void *)ich : (void *)&haupt;
    for (;;) {
        if (!s->wer) { s->wer = w; r = 1; break; } if (s->wer == w || imirq || !ms) break;
        if (!t0) t0 = k_ms() | 1; a = k_ms() - t0; if ((long)a < 0) a = 0; if (ms != KW_IMMER && a >= ms) break;
        s->warten++; faden_harre(&s->w, ms == KW_IMMER ? ms : ms - a); s->warten--;
    }
    if (r && k_pruef) pruef_sperre(w, s, 1); k_wieder(fl); return r;
}
static void __cdecl d_entsperr(KSPERRE *s)
{
    u32 fl = k_sperre(); if (s->wer != (ich ? (void *)ich : (void *)&haupt)) kprintf("K32: entsperr() von einem, der die Sperre nicht hat\n"); else { if (k_pruef) pruef_sperre(0, s, 0); s->wer = 0; if (s->warten && !s->w.n) faden_wecke(&s->w); } k_wieder(fl);
}
void faden_dienste(KDIENST *k) { k->faden = d_faden; k->abgeben = faden_ab; k->harre = faden_harre; k->wecke = faden_wecke; k->sperr = d_sperr; k->entsperr = d_entsperr; }
