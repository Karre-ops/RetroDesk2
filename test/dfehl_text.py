# dfehl_text.py A B: Meldungskasten in der Bildmitte in beiden Bildern gleich (Titelzeile und Rand duerfen abweichen)?
import sys
def lies(n):
    b = open(n, 'rb').read(); k = b.split(None, 4); w, h = int(k[1]), int(k[2]); return w, h, b[-w * h * 3:]
w, h, a = lies(sys.argv[1]); _, _, b = lies(sys.argv[2])
d = [i for y in range(h // 2 - 12, h // 2 + 4) for i in range((y * w + w // 2 - 100) * 3, (y * w + w // 2 + 100) * 3) if a[i] != b[i]]
print('       Textfeld:', len(d), 'Bytes abweichend'); sys.exit(1 if d else 0)
