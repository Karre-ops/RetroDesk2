# Symbole fuer das Optionen-Fenster (apps/zentrale): farbig (farbe/*.TXT), schwarz-weiss und CGA (*.TXT, *_C.TXT), 1-Bit-RDB (*.ICO)
import subprocess,os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); Z='apps/zentrale/'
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
def anzeige():
    b=K(); schirm(b); b.f(4,4,24,15,'.')
    for k,c in enumerate('byGcrm'): b.f(4+k*4,4,4,11,c)
    b.f(4,15,24,1,'#')
    for k,c in enumerate('#dg.'): b.f(4+k*6,16,6,3,c)
    return b
def klang():
    b=K(); b.r(3,2,17,28,'#','n'); b.f(4,3,15,1,'y'); b.r(7,5,9,7,'#','d'); b.f(10,7,3,3,'#'); b.r(5,14,13,13,'#','d'); b.r(8,17,7,7,'#','g'); b.f(10,19,3,3,'#')
    for x,h in ((22,8),(25,14),(28,20)): b.f(x,16-h//2,2,h,'b')
    return b
def eingabe():
    b=K(); b.r(1,15,22,13,'#','g'); b.f(2,16,20,1,'.')
    for j in range(3):
        for i in range(6): b.f(3+i*3+(j&1),18+j*3,2,2,'.' if i<5 else 'd')
    b.f(7,27,11,1,'#'); b.r(22,6,9,14,'#','.'); b.f(26,6,1,6,'#'); b.f(22,11,9,1,'#'); b.f(23,7,3,4,'c'); b.f(25,2,1,4,'#'); b.f(12,2,14,1,'#'); b.f(12,2,1,13,'#'); return b
def geraete():
    b=K(); b.r(2,6,27,17,'#','G'); b.f(1,3,2,26,'#'); b.f(1,5,1,20,'g'); b.f(7,23,16,4,'#'); b.f(8,23,14,3,'y')
    for i in range(8,22,2): b.f(i,23,1,3,'n')
    b.r(6,9,9,8,'#','d'); b.f(8,11,5,1,'g'); 
    for i in range(4): b.r(17+(i%2)*6,9+(i//2)*6,5,4,'#','d')
    b.f(6,19,8,1,'y'); return b
def netz():
    b=K()
    for x,y in ((1,2),(17,14)):
        b.r(x,y,14,10,'#','g'); b.r(x+2,y+2,10,6,'#','c'); b.f(x+5,y+10,4,2,'#'); b.r(x+1,y+12,12,3,'#','g')
    b.f(8,17,1,7,'r'); b.f(8,24,9,1,'r'); b.f(15,7,8,1,'r'); b.f(23,7,1,7,'r'); return b
def programme():
    b=K(); b.r(2,9,26,20,'#','n'); b.f(3,10,24,2,'y'); b.f(13,9,4,8,'.'); b.f(13,9,1,8,'#'); b.f(16,9,1,8,'#'); b.r(6,1,18,9,'#','.'); b.f(7,2,16,2,'b'); b.f(8,6,8,1,'#'); b.f(8,8,11,1,'#'); b.r(5,20,10,7,'#','.'); b.f(7,22,6,1,'#'); b.f(7,24,4,1,'#'); return b
def system():
    b=K(); b.r(7,1,18,29,'#','g'); b.f(8,2,16,1,'.'); b.r(10,4,12,4,'#','.'); b.f(12,6,8,1,'#'); b.r(10,9,12,4,'#','.'); b.f(12,11,8,1,'#')
    b.r(10,15,5,4,'#','G'); b.r(17,15,5,4,'#','r')
    for y in range(21,28,2): b.f(10,y,12,1,'d')
    b.f(5,30,22,1,'#'); return b
MONO={'#':'#',' ':' ','.':'.','g':'.','y':'.','c':'.','G':'.','b':'#','d':'#','n':'.','r':'#','m':'#'}
def speichern(n,b,mono,cga):
    open(Z+'farbe/%s.TXT'%n,'w').write('\n'.join(''.join(l) for l in b.p)+'\n')
    for k,q in ((n,mono.p),(n+'_C',cga.p[:16])): open(Z+k+'.TXT','w').write('\n'.join(''.join(MONO[c] for c in l) for l in q)+'\n')
    subprocess.run(['python3','tools/mkrdb.py',Z+n+'.ICO',Z+n+'.TXT',Z+n+'_C.TXT','--cga'],check=True,stdout=subprocess.DEVNULL)
A=dict(ZENTRALE=[
" ############################## ",
" #............................# ",
" #.##########################.# ",
" #.#.########...########...##.# ",
" #.##########################.# ",
" #.#....###...###....###.....#.# "[:32],
" #.#....#..#..#..#..#...#....#.# "[:32],
" #.#....###...#..#.....#.....#.# "[:32],
" #.#....#..#..###....####....#.# "[:32],
" #.##########################.# ",
" #............................# ",
" ############################## ",
"            ########            ",
"      ####################      ",
"      #............#####.#      ",
"      ####################      "])
A=dict(ZENTRALE=zentrale,ANZEIGE=anzeige,KLANG=klang,EINGABE=eingabe,GERAETE=geraete,NETZ=netz,PROGRAMM=programme,SYSTEM=system)
for n,g in A.items():
    K=B; b=g(); m=g(); K=H; h=g()
    for q,teil in ((m,1),(h,2)):
        if n=='ZENTRALE':
            for y in range(8//teil,18//teil):
                for x in range(4,28): q.p[y][x]='#' if q.p[y][x] in '.y' else '.'
        if n=='ANZEIGE':
            for x in range(4,28):
                for y in range((4 if teil==1 else 3),(15 if teil==1 else 8)):
                    k=(x-4)//4; q.p[y][x]='#' if k==0 or (k==1 and (x+y)%2==0) or (k==2 and y%2==0) or (k==3 and x%2==0) or (k==4 and (x+y)%4==0) else '.'
        if n=='EINGABE':
            for j in range(3):
                for i in range(6): q.f(3+i*3+(j&1),18+j*3,2,2 if teil==1 else 1,'#')
        if n=='GERAETE':
            for x in range(8,22):
                for y in range(23//teil,(26 if teil==1 else 13)): q.p[y][x]='#' if x%2==0 else '.'
    speichern(n,b,m,h)
