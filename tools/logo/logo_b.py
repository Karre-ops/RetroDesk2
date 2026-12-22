# Logo B im RD2-Stil: nur Systemfarben (VGA 16), Fenster mit Titelzeile und Schliessfeld wie in RD2
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logo_a import neu, f, r, dd, zwei, Image
SW=(0,0,0); WE=(255,255,255); BL=(0,0,170); TU=(0,170,170); RO=(170,0,0); GE=(255,255,85); DG=(85,85,85)
def fenster(flaeche):
    i,d=neu(); f(d,2,2,60,60,SW); f(d,3,3,58,58,WE); f(d,3,3,58,11,BL); f(d,3,14,58,1,SW)
    f(d,52,5,7,7,SW); f(d,53,6,5,5,WE)
    for k in range(5): f(d,53+k,6+k,1,1,SW); f(d,57-k,6+k,1,1,SW)
    f(d,6,7,22,1,WE); f(d,6,9,22,1,WE)
    f(d,3,15,58,46,flaeche); return i,d
def streifen(d,cs):
    for k,c in enumerate(cs): f(d,8,46+k*4,32,3,c)
x,d=fenster(TU); r(d,8,18,22,25,6,WE); dd(d,33,18,22,25,6,WE); streifen(d,(WE,GE,BL)); zwei(d,44,45,11,14,3,GE); b2=x
if __name__ == "__main__": os.makedirs('docs/bilder', exist_ok=True); b2.resize((512, 512), Image.NEAREST).save('docs/bilder/logo_b.png', optimize=True)
