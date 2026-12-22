# Logo A von RetroDesk 2 (Bildschirm): GitHub, Schreibtisch, 3D-PC. 64x64 Punkte -> docs/bilder/logo.png (512), vorschau.png (1280x640).
# (c) 2026 Karsten, GPL-2.0-or-later. Aufruf: python3 tools/logo/logo_a.py
import os; os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))   # Wurzel des Repos
from PIL import Image, ImageDraw, ImageFont
P=(0,128,128); PD=(0,84,92); N=(0,0,128); A=(255,176,0); W=(244,240,224); K=(20,22,32); B=(206,196,170); BD=(150,140,116); R=(214,70,44); H=(232,226,206)
def neu(c=None): i=Image.new('RGBA',(64,64),(c+(255,)) if c else (0,0,0,0)); return i,ImageDraw.Draw(i)
def f(d,x,y,w,h,c): d.rectangle((x,y,x+w-1,y+h-1),fill=c+(255,))
def r(d,x,y,w,h,t,c):      # R im Kasten w x h, Strich t
    f(d,x,y,t,h,c); f(d,x,y,w-2,t,c); m=y+(h-t)//2; f(d,x,m,w-2,t,c); f(d,x+w-t,y+2,t,m-y+t-4,c)
    for k in range(h-(m-y)-t):
        o=(w-t-(t+2))*(k+1)//max(1,h-(m-y)-t); f(d,x+t+2+o,m+t+k,t,1,c)
def dd(d,x,y,w,h,t,c): f(d,x,y,t,h,c); f(d,x,y,w-3,t,c); f(d,x,y+h-t,w-3,t,c); f(d,x+w-t,y+3,t,h-6,c); f(d,x+w-t-1,y+2,t-1,1,c); f(d,x+w-t-1,y+h-3,t-1,1,c)
def zwei(d,x,y,w,h,t,c):
    f(d,x+1,y,w-3,t,c); f(d,x,y+1,t,t+1,c); m=y+(h-t)//2; f(d,x+w-t,y+2,t,m-y-1,c); f(d,x,y+h-t,w,t,c)
    n=y+h-t-m
    for k in range(n+1): f(d,x+(w-t-1)*(n-k)//n if n else x,m+k,t+1,1,c)
def rahmen(d,x,y,w,h,c,hc): f(d,x,y,w,h,c); f(d,x,y,w,1,hc); f(d,x,y,1,h,hc)
# A: Bildschirm mit Fenster
a,d=neu(); f(d,5,3,54,46,K); f(d,6,4,52,44,B); f(d,6,4,52,1,H); f(d,6,4,1,44,H); f(d,6,47,52,1,BD); f(d,57,4,1,44,BD)
f(d,10,8,44,34,K); f(d,11,9,42,32,P); f(d,11,9,42,6,N); f(d,47,10,4,4,W); f(d,13,11,12,2,W)
r(d,14,18,12,20,3,W); dd(d,27,18,12,20,3,W); zwei(d,40,18,11,20,3,A); f(d,45,44,4,2,R); f(d,51,44,3,2,(60,200,90))
f(d,24,49,16,4,K); f(d,25,49,14,4,BD); f(d,14,53,36,7,K); f(d,15,54,34,5,B); f(d,15,54,34,1,H); f(d,40,56,7,1,K)

def bilder():
    os.makedirs('docs/bilder', exist_ok=True); a.resize((512, 512), Image.NEAREST).save('docs/bilder/logo.png', optimize=True)
    v = Image.new('RGB', (1280, 640), (0, 128, 128)); q = ImageDraw.Draw(v); q.rectangle((0, 0, 1279, 39), fill=(255, 255, 255)); q.rectangle((0, 40, 1279, 42), fill=(0, 0, 0))
    g = a.resize((512, 512), Image.NEAREST); v.paste(g, (70, 88), g)
    from PIL import ImageFont
    F = '/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf'
    q.text((640, 210), 'RetroDesk 2', fill=(255, 255, 255), font=ImageFont.truetype(F % '-Bold', 84))
    q.text((644, 330), 'Grafische Oberfläche für PCs\nvom 8088 bis zum Pentium', fill=(255, 255, 255), font=ImageFont.truetype(F % '', 38), spacing=14)
    v.save('docs/bilder/vorschau.png', optimize=True)
if __name__ == '__main__': bilder()
