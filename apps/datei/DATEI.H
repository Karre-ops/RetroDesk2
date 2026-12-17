/* DATEI.H - gemeinsam fuer RDDATEI.EXE (Dateimanager) und DATFTP.MOD (FTP-Teil, nur bei Bedarf geladen).
 * Das Modul arbeitet ueber die Nachrichten des Hauptfensters: RDDATEI reicht M_NET*, M_TIMER (Nr. FT_UHR) durch,
 * das Modul meldet mit SendMessage(w, M_FTP, FM_*, ...). */
#define M_FTP     (M_USER + 1)
#define FM_STAND  1                               /* Statuszeile: p2 = FSTAND */
#define FM_ANFANG 2                               /* Liste beginnt, p2 = Serverpfad */
#define FM_DATEI  3                               /* ein Eintrag: p2 = FDATEI */
#define FM_LISTE  4                               /* Liste vollstaendig, p2 = Serverpfad */
#define FM_FEHLER 5                               /* Befehl abgelehnt, Verbindung steht noch: p2 = FSTAND */
#define FM_WEG    6                               /* getrennt: p2 = FSTAND (nr 0: auf Wunsch) */
#define FM_LAUF   7                               /* Fortschritt eines Auftrags: p2 = FLAUF */
#define FM_FRAGE  8                               /* gepostet: p2 = Ziel, das es schon gibt; Antwort mit F_ANTWORT */
#define FM_FERTIG 9                               /* gepostet: Auftrag beendet, p2 = FSTAND (nr 0 = ohne Fehler) */
#define FT_UHR    2                               /* Zeitgeber des Moduls */
#define FT_PUMPE  4
#define FN 48                                     /* Servername hoechstens, mit 0 */
typedef struct { WORD nr; LPCSTR text; } FSTAND;  /* nr = Text im Hauptprogramm, dahinter text */
typedef struct { LPCSTR name; BYTE attr; WORD dat, zeit; DWORD gr; } FDATEI;

typedef struct { WORD nr; LPCSTR name; DWORD ist, soll; WORD zahl; } FLAUF;   /* soll 0xFFFFFFFF = unbekannt, zahl = fertige Dateien */

/* Auftraege: namen = "A.TXT\0ORDNER/\0\0" (auf dem Server haben Ordner hinten einen /) */
#define FA_LADEN   1                              /* Server -> lokal */
#define FA_SENDEN  2                              /* lokal -> Server */
#define FA_LOESCH  3
#define FA_NEU     4                              /* Ordner namen anlegen */
#define FA_UM      5                              /* von server nach lokal (hier auch ein Serverpfad) umhaengen; neu = neuer Name oder "" */
#define FA_WEG     0x80                           /* Quelle danach loeschen (verschieben) */

/* Funktionen des Moduls (ModProc 1..7) */
typedef WORD (RDAPI *F_START)(HWND w, LPCSTR ini, LPCSTR ziel, WORD test);   /* verbinden; ziel "" = Anmeldeordner; 0 = laeuft */
typedef WORD (RDAPI *F_MSG)(HWND w, WORD msg, WORD p1, DWORD p2);            /* 1 = war fuer das Modul */
typedef WORD (RDAPI *F_ORDNER)(LPCSTR ziel);                                  /* 0 = laeuft, 1 = beschaeftigt, 2 = nicht verbunden */
typedef WORD (RDAPI *F_ENDE)(void);
typedef WORD (RDAPI *F_AUFTRAG)(WORD art, LPCSTR lokal, LPCSTR server, LPCSTR namen, LPCSTR neu);   /* 0 = laeuft, 1 = beschaeftigt, 2 = nicht verbunden, 3 = Speicher */
typedef WORD (RDAPI *F_ANTWORT)(WORD id);                                     /* ID_YES, ID_ALLE, ID_NO, ID_CANCEL */
typedef WORD (RDAPI *F_ABBRUCH)(void);

/* Texte der Statusmeldungen (RDDATEI.RC) */
#define T_KEINSRV 40
#define T_VERB    41
#define T_KEINNETZ 42
#define T_DNS     43
#define T_KEINEV  44
#define T_SRVWEG  45
#define T_ABGEL   46
#define T_LISTE   47
#define T_LADE    48
#define T_SENDE   49
#define T_LOKAL   50                              /* lokal nicht lesbar oder schreibbar */
#define T_UNVOLL  51
#define T_ZUVIEL  52
#define T_ABBR    53
#define T_SPEICH  54
