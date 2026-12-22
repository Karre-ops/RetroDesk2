# Logo B2 als Rechtecke fuer die Shell (src/shell/LOGO.H): Startbild und Info zeichnen es mit FillRect. Aufruf: python3 tools/logo/logo_c.py
# (c) 2026 Karsten, GPL-2.0-or-later
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import logo_a
L=[]; alt=logo_a.f
def f(d,x,y,w,h,c):
    if w>0 and h>0: L.append((x,y,w,h,c))
    alt(d,x,y,w,h,c)
logo_a.f=f; import logo_b as b     # logo_b zeichnet beim Laden mit f
n=max(i for i,l in enumerate(L) if l[:4]==(2,2,60,60)); L=L[n:]
def nr(l): x,y,w,h,c=l; return {b.SW:0,b.BL:2,b.TU:3,b.GE:4}.get(c, 5 if y>15 else 1)
o=[]
for l in L:                         # gleiche Farbe, Streifen untereinander zusammenfassen
    e=(*l[:4],nr(l))
    if o and o[-1][0]==e[0] and o[-1][2]==e[2] and o[-1][4]==e[4] and o[-1][1]+o[-1][3]==e[1]: q=o[-1]; o[-1]=(q[0],q[1],q[2],q[3]+e[3],q[4])
    else: o.append(e)
with open('src/shell/LOGO.H','w') as d:
    d.write('/* LOGO.H - erzeugt von tools/logo/logo_c.py: Logo B2, Rechtecke x, y, w, h (von 64), Farbe: 0 schwarz, 1 weiss, 2 blau, 3 tuerkis, 4 gelb, 5 weisse Schrift */\n')
    d.write('static const BYTE logo_r[][5] = { %s };\n' % ', '.join('{ %d,%d,%d,%d,%d }'%e for e in o))
print(len(o),'Rechtecke')
