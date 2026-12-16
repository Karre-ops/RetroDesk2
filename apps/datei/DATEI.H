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
#define FT_UHR    2                               /* Zeitgeber des Moduls */
#define FN 48                                     /* Servername hoechstens, mit 0 */
typedef struct { WORD nr; LPCSTR text; } FSTAND;  /* nr = Text im Hauptprogramm, dahinter text */
typedef struct { LPCSTR name; BYTE attr; WORD dat, zeit; DWORD gr; } FDATEI;

/* Funktionen des Moduls (ModProc 1..4) */
typedef WORD (RDAPI *F_START)(HWND w, LPCSTR ini, LPCSTR ziel, WORD test);   /* verbinden; ziel "" = Anmeldeordner; 0 = laeuft */
typedef WORD (RDAPI *F_MSG)(HWND w, WORD msg, WORD p1, DWORD p2);            /* 1 = war fuer das Modul */
typedef WORD (RDAPI *F_ORDNER)(LPCSTR ziel);                                  /* 0 = laeuft, 1 = beschaeftigt, 2 = nicht verbunden */
typedef WORD (RDAPI *F_ENDE)(void);

/* Texte der Statusmeldungen (RDDATEI.RC) */
#define T_KEINSRV 40
#define T_VERB    41
#define T_KEINNETZ 42
#define T_DNS     43
#define T_KEINEV  44
#define T_SRVWEG  45
#define T_ABGEL   46
#define T_LISTE   47
