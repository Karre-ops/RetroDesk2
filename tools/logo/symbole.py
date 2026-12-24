# Symbole fuer das Optionen-Fenster (apps/optionen): farbig (farbe/*.TXT), schwarz-weiss und CGA (*.TXT, *_C.TXT), 1-Bit-RDB (*.ICO)
import subprocess,os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); Z='apps/optionen/'
class B:
    def __init__(s): s.p=[[' ']*32 for _ in range(32)]
    def f(s,x,y,w,h,c):
        for j in range(y,y+h):
            for i in range(x,x+w):
                if 0<=i<32 and 0<=j<32: s.p[j][i]=c
    def r(s,x,y,w,h,c,i): s.f(x,y,w,h,c); s.f(x+1,y+1,w-2,h-2,i)
    def t(s,x,y,zeilen,c):
        for j,l in enumerate(zeilen):
            for i,k in enumerate(l):
                if k=='#': s.f(x+i,y+j,1,1,c)
class H(B):
    def f(s,x,y,w,h,c):
        a=y//2; e=max(a+1,(y+h)//2)
        for j in range(a,e):
            for i in range(x,x+w):
                if 0<=i<32 and 0<=j<16: s.p[j][i]=c
    def r(s,x,y,w,h,c,i):
        a=y//2; e=max(a+3,(y+h)//2)
        for j in range(a,min(16,e)):
            for k in range(x,x+w):
                if 0<=k<32: s.p[j][k]=c if j in (a,e-1) or k in (x,x+w-1) else i
    def t(s,x,y,z,c):
        kl={'#...#':0}
        Z=(["###.","#..#","###.","#..#"],["###.","#..#","#..#","###."],["###.",'..#.','.#..','####'])[(x-6)//6]
        for j,l in enumerate(Z):
            for i,k in enumerate(l):
                if k=='#': s.p[4+j][x+i]=c
K=B
def schirm(b):                                       # Monitor wie Logo A
    b.r(1,1,30,22,'#','g'); b.f(2,2,28,1,'.'); b.r(3,3,26,17,'#','c'); b.f(4,4,24,3,'b'); b.f(25,5,2,1,'.'); b.f(6,5,8,1,'.'); b.f(25,21,3,1,'G')
    b.f(12,23,8,2,'#'); b.f(13,23,6,1,'d'); b.r(6,25,20,5,'#','g'); b.f(19,27,5,1,'#')
def zentrale():
    b=K(); schirm(b); b.t(6,9,["####.","#...#","#...#","####.","#.#..","#..#.","#...#","#...#"],'.'); b.t(12,9,["####.","#...#","#...#","#...#","#...#","#...#","#...#","####."],'.'); b.t(18,9,[".###.","#...#","....#","...#.","..#..",".#...","#....","#####"],'y'); return b
# Bereiche in den Farben des Logos (24.12.2026): graues Gehaeuse, blaue Leiste, tuerkise Flaeche, Gelb als Akzent
def anzeige():
    b=K(); schirm(b); b.f(4,7,24,12,'c')
    b.r(6,9,11,8,'#','.'); b.f(7,10,9,2,'b'); b.r(14,11,12,7,'#','y'); b.f(15,12,10,2,'b'); return b
def klang():
    b=K(); b.r(2,1,18,29,'#','g'); b.r(4,3,14,25,'#','c'); b.f(5,4,12,3,'b'); b.f(6,5,5,1,'.'); b.r(8,8,6,6,'#','.'); b.f(10,10,2,2,'#'); b.r(6,15,10,11,'#','.'); b.r(8,17,6,7,'#','y')
    for x,h in ((22,8),(25,14),(28,20)): b.f(x,16-h//2,2,h,'b')
    return b
def eingabe():
    b=K(); b.r(1,15,21,14,'#','g'); b.f(2,16,19,2,'b'); b.f(3,16,6,1,'.')
    for j in range(3):
        for i in range(5): b.f(3+i*3+(j&1),19+j*3,2,2,'.')
    b.f(18,19,2,8,'c'); b.r(21,9,10,16,'#','g'); b.f(22,10,8,5,'c'); b.f(26,10,1,5,'#'); b.f(22,15,8,1,'#'); b.f(27,10,3,5,'y')
    b.f(26,3,1,6,'#'); b.f(12,3,14,1,'#'); b.f(12,3,1,12,'#'); return b
def drucker():
    b=K(); b.r(7,1,18,13,'#','.'); b.f(8,2,16,3,'b'); b.f(10,3,6,1,'.'); b.f(10,7,12,1,'#'); b.f(10,9,12,1,'#'); b.f(10,11,7,1,'#')
    b.r(1,13,30,11,'#','g'); b.f(2,14,28,1,'.'); b.r(5,17,16,3,'#','c'); b.f(24,17,4,2,'y'); b.r(6,22,20,8,'#','.'); b.f(9,25,13,1,'#'); b.f(9,27,8,1,'#'); return b
def netz():
    b=K()
    for x,y in ((1,1),(15,14)):
        b.r(x,y,16,12,'#','g'); b.r(x+2,y+2,12,8,'#','c'); b.f(x+3,y+3,10,2,'b'); b.f(x+4,y+3,3,1,'.'); b.f(x+6,y+12,4,1,'#'); b.r(x+2,y+13,12,3,'#','g')
    b.f(17,6,8,2,'b'); b.f(23,6,2,8,'b'); b.f(6,17,2,9,'b'); b.f(6,24,11,2,'b'); return b
def programme():
    b=K(); b.r(1,2,20,17,'#','c'); b.f(2,3,18,3,'b'); b.f(4,4,6,1,'.'); b.f(17,4,2,1,'.')
    b.r(11,12,20,17,'#','.'); b.f(12,13,18,3,'b'); b.f(14,14,6,1,'.'); b.f(27,14,2,1,'.'); b.r(14,18,6,6,'#','y'); b.f(22,19,6,1,'#'); b.f(22,22,6,1,'#'); b.f(14,26,14,1,'#'); return b
def system():
    b=K(); b.r(6,1,20,28,'#','g'); b.f(7,2,18,1,'.'); b.r(9,4,14,4,'#','.'); b.f(11,6,10,1,'#'); b.r(9,9,14,8,'#','c'); b.f(10,10,12,2,'b'); b.f(11,10,4,1,'.'); b.f(11,13,2,1,'.'); b.f(14,13,2,1,'.'); b.f(17,13,4,2,'y')
    for y in (19,21,23): b.f(9,y,9,1,'d')
    b.f(20,19,3,2,'G'); b.f(20,23,3,2,'y'); b.f(4,29,24,1,'#'); return b
# CGA: 32x16 Punkte, doppelt so hoch wie breit; von Hand, weil das Halbieren die Linien verklumpt
def cga(n):
    b=B(); r=b.r; f=b.f
    if n=='ANZEIGE': r(1,0,30,12,'#','.'); r(3,1,26,10,'#','.'); f(4,2,24,1,'#'); r(6,4,11,5,'#','.'); f(6,4,11,1,'#'); r(14,6,12,4,'#','.'); f(14,6,12,1,'#'); f(12,12,8,1,'#'); r(6,13,20,3,'#','.')
    if n=='KLANG':
        r(2,0,18,16,'#','.'); f(5,1,12,1,'#'); r(8,3,6,3,'#','.'); r(6,7,10,7,'#','.'); r(9,9,4,3,'#','.')
        for x,h in ((22,4),(25,7),(28,10)): f(x,8-h//2,2,h,'#')
    if n=='EINGABE':
        f(12,1,14,1,'#'); f(12,1,1,6,'#'); f(26,1,1,4,'#'); r(21,4,10,9,'#','.'); f(26,4,1,3,'#'); f(21,7,10,1,'#'); r(1,7,21,8,'#','.')
        for j in (9,11,13):
            for i in range(6): f(3+i*3,j,2,1,'#')
    if n=='DRUCKER': r(7,0,18,7,'#','.'); f(10,2,12,1,'#'); f(10,4,8,1,'#'); r(1,6,30,7,'#','.'); f(5,8,14,1,'#'); f(24,8,4,1,'#'); r(6,10,20,6,'#','.'); f(9,12,13,1,'#'); f(9,14,8,1,'#')
    if n=='NETZ':
        f(17,3,7,1,'#'); f(23,3,2,5,'#'); f(7,8,2,5,'#'); f(7,12,9,1,'#')
        for x,y in ((1,0),(15,8)): r(x,y,16,6,'#','.'); f(x+3,y+2,10,2,'#'); f(x+6,y+6,4,1,'#'); f(x+2,y+7,12,1,'#')
    if n=='PROGRAMM': r(1,0,20,10,'#','.'); f(1,1,20,1,'#'); r(11,5,20,11,'#','.'); f(11,6,20,1,'#'); r(14,8,6,4,'#','.'); f(22,8,6,1,'#'); f(22,10,6,1,'#'); f(14,13,14,1,'#')
    if n=='SYSTEM': r(6,0,20,15,'#','.'); f(9,2,14,1,'#'); r(9,4,14,5,'#','.'); f(9,5,14,1,'#'); f(9,10,9,1,'#'); f(9,12,9,1,'#'); f(20,10,3,1,'#'); f(20,12,3,1,'#'); f(4,15,24,1,'#')
    return b
MONO={'#':'#',' ':' ','.':'.','g':'.','y':'.','c':'.','G':'.','b':'#','d':'#','n':'.','r':'#','m':'#'}
def speichern(n,b,mono,cga):
    open(Z+'farbe/%s.TXT'%n,'w').write('\n'.join(''.join(l) for l in b.p)+'\n')
    for k,q in ((n,mono.p),(n+'_C',cga.p[:16])): open(Z+k+'.TXT','w').write('\n'.join(''.join(MONO[c] for c in l) for l in q)+'\n')
    subprocess.run(['python3','tools/mkrdb.py',Z+n+'.ICO',Z+n+'.TXT',Z+n+'_C.TXT','--cga'],check=True,stdout=subprocess.DEVNULL)
A=dict(OPTIONEN=zentrale,ANZEIGE=anzeige,KLANG=klang,EINGABE=eingabe,DRUCKER=drucker,NETZ=netz,PROGRAMM=programme,SYSTEM=system)
for n,g in A.items():
    K=B; b=g(); m=g(); K=H; h=g() if n=='OPTIONEN' else cga(n)
    for q,teil in ((m,1),(h,2)):
        if n=='OPTIONEN':
            for y in range(8//teil,18//teil):
                for x in range(4,28): q.p[y][x]='#' if q.p[y][x] in '.y' else '.'
        if n=='EINGABE' and teil==1:
            for j in range(3):
                for i in range(5): q.f(3+i*3+(j&1),19+j*3,2,2,'#')
    speichern(n,b,m,h)
