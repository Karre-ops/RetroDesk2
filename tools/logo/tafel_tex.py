# Texturen der 3D-Testtafel (apps/tafel3d/TEXTUR.H): 128x128, Farbnummer = Rampe * 16 + Helligkeit. Aufruf: python3 tools/logo/tafel_tex.py
# (c) 2026 Karsten, GPL-2.0-or-later
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logo_a import a, neu, f, r, zwei, Image, ImageDraw, P, PD, N, A, W, K, B, BD, R, H
from logo_b import b2 as b
import numpy as np
NF=(16,18,34)
RA=[(206,196,170),(244,240,224),(0,150,150),(0,0,150),(255,176,0),(214,70,44),(110,112,120),(60,200,90),(150,140,116),(40,44,60),(255,255,255),(0,128,128),(255,255,85),(0,170,170)]
RA+= [(16,18,34)]*(16-len(RA))
def num(im):
    a=np.array(im.convert('RGB')).astype(int); t=np.array([[ [NF[c]+(r[c]-NF[c])*l/15 for c in range(3)] for l in range(16)] for r in RA[:14]]).reshape(-1,3)
    d=((a[:,:,None,:]-t[None,None])**2).sum(3); return d.argmin(2).astype(np.uint8)
def gross(): i=Image.new('RGBA',(128,128),B+(255,)); return i,ImageDraw.Draw(i)
T={}
# Bildschirm vorn: Rahmen und Schirm mit Logo
i,d=gross(); f(d,0,0,128,2,H); f(d,0,0,2,128,H); f(d,0,126,128,2,BD); f(d,126,0,2,128,BD); f(d,10,9,108,98,BD); f(d,13,12,102,92,K)
s=a.crop((11,9,53,41)).resize((98,88),Image.NEAREST); i.paste(s,(15,14)); f(d,98,113,8,4,(60,200,90)); f(d,16,113,30,3,BD); f(d,109,111,8,8,BD); T['schirm']=i
# Gehaeuse vorn: Laufwerke, Schild, Tasten
i,d=gross(); f(d,0,0,128,6,H); f(d,0,120,128,8,BD)
for y in (14,64): f(d,70,y,50,42,BD); f(d,72,y+4,46,34,(180,170,146)); f(d,74,y+16,42,7,K); f(d,106,y+27,8,6,(60,200,90) if y==14 else R)
l=b.resize((30,72),Image.BOX); i.paste(l,(6,20),l)
for x in range(42,64,5): f(d,x,18,2,90,BD)
f(d,8,100,10,12,R); f(d,22,100,10,12,K); T['front']=i
# Seite: Lueftungsschlitze
i,d=gross(); f(d,0,0,128,4,H); f(d,0,124,128,4,BD)
for x in range(16,112,8): f(d,x,70,4,40,BD); 
T['seite']=i
# Tastatur von oben
i,d=gross(); f(d,0,0,128,4,H)
for z in range(5):
    x=4
    while x<120:
        w=8
        if z==4 and x==28: w=52
        if x+w>124: break
        g=x>94; f(d,x,10+z*22,w-1,17,W if not (g or z==0) else (200,196,186)); f(d,x,24+z*22,w-1,3,BD); x+=w+1
T['tasten']=i
l,d=gross(); d.rectangle((0,0,127,127),fill=(255,0,255,255)); q=b.resize((128,128),Image.NEAREST); l.paste(q,(0,0),q); T['logo']=l
c,d=gross()
for y in range(8):
    for x in range(8): f(d,x*16,y*16,16,16,(255,255,255) if (x+y)&1 else (0,0,150))
f(d,0,0,128,2,(214,70,44)); f(d,0,0,2,128,(214,70,44)); T['karo']=c
with open('apps/tafel3d/TEXTUR.H','w') as o:
    o.write('/* TEXTUR.H - erzeugt von tools/logo/tafel_tex.py: Texturen 128x128, Farbnummer = Rampe * 16 + Helligkeit; 0xFF = Loch; gepackt (Anzahl, Farbe) */\n')
    o.write('static const BYTE rampen[16][3] = { %s };\n' % ', '.join('{ %d, %d, %d }' % tuple(c) for c in RA))
    for k,i in T.items():
        n=num(i)
        if k=='logo': m=np.array(i.convert('RGB')); n[(m==(255,0,255)).all(2)]=0xFF
        n=n.flatten(); q=[]; z=0
        while z<16384:                         # gepackt: Anzahl, Farbnummer
            e=z
            while e<16384 and n[e]==n[z] and e-z<255: e+=1
            q+=[e-z,int(n[z])]; z=e
        o.write('static BYTE t_%s[16384]; static const BYTE p_%s[] = {\n' % (k,k) + '\n'.join(','.join(map(str,q[z:z+64]))+',' for z in range(0,len(q),64)) + '\n};\n')
    o.write('static const struct { BYTE *t; const BYTE *p; } texturen[] = { %s };\n' % ', '.join('{ t_%s, p_%s }' % (k,k) for k in T))
