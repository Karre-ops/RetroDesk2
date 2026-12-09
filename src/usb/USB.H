/* USB.H - gemeinsame Typen und Helfer des Treibers RDUSB.SYS (09.12.2026), GPL v2 oder spaeter. */
typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned long DWORD;
#define FAR __far
#define MK_FP(s, o) ((void FAR *)(((DWORD)(s) << 16) | (WORD)(o)))

/* ---- Prozessor und Ports (386-Befehle im 16-Bit-Code) ---- */
BYTE inb(WORD p);
#pragma aux inb = "in al,dx" parm [dx] value [al]
void outb(WORD p, BYTE v);
#pragma aux outb = "out dx,al" parm [dx] [al]
WORD inw(WORD p);
#pragma aux inw = "in ax,dx" parm [dx] value [ax]
void outw(WORD p, WORD v);
#pragma aux outw = "out dx,ax" parm [dx] [ax]
DWORD inl(WORD p);
#pragma aux inl = "in eax,dx" "mov edx,eax" "shr edx,16" parm [dx] value [dx ax]
void outl(WORD p, DWORD v);
#pragma aux outl = "shl ecx,16" "mov cx,ax" "mov eax,ecx" "out dx,eax" parm [dx] [cx ax] modify [ax cx]
DWORD fsrd(DWORD a);                              /* Unreal: FS hat Basis 0, Grenze 4 GB */
#pragma aux fsrd = "shl edx,16" "mov dx,ax" "mov eax,fs:[edx]" "mov edx,eax" "shr edx,16" parm [dx ax] value [dx ax]
void fswr(DWORD a, DWORD v);
#pragma aux fswr = "shl edx,16" "mov dx,ax" "shl ecx,16" "mov cx,bx" "mov fs:[edx],ecx" parm [dx ax] [cx bx] modify [dx cx]
WORD smsw(void);
#pragma aux smsw = "smsw ax" value [ax]
WORD getcs(void);
#pragma aux getcs = "mov ax,cs" value [ax]
void cli(void);
#pragma aux cli = "cli"
void sti(void);
#pragma aux sti = "sti"
void unreal(void);
void fcopy(void FAR *d, const void FAR *s, WORD n);
#pragma aux fcopy = "push ds" "mov ds,dx" "shr cx,1" "rep movsw" "adc cx,cx" "rep movsb" "pop ds" parm [es di] [dx si] [cx] modify [si di cx]
void nfill(void *d, BYTE v, WORD n);
#pragma aux nfill = "push es" "push ds" "pop es" "rep stosb" "pop es" parm [di] [al] [cx] modify [di cx]
