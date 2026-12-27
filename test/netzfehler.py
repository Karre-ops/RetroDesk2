#!/usr/bin/env python3
"""Gegenstelle auf Rahmenebene fuer test/netzfehler.sh (QEMU -netdev socket,udp): ARP, DHCP, DNS, UDP, TCP-Server auf 7007.
netzfehler.py FALL VMPORT EIGENPORT SEKUNDEN. Verliert, faelscht und verschweigt Pakete je nach FALL; Ergebnis auf der Ausgabe."""
import socket, struct, sys, time
FALL, VP, EP, SEK = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(('127.0.0.1', EP)); s.settimeout(0.05)
M = b'\x52\x55\x0a\x00\x02\x02'; IP = b'\x0a\x00\x02\x02'; FREMD = b'\x0a\x00\x02\x63'; T0 = time.time(); RD = b'\x0a\x00\x02\x0f'
def log(*a): print('%6.2f' % (time.time() - T0), *a, flush=True)
def cs(b):
    b += b'\0' * (len(b) & 1); x = sum(struct.unpack('!%dH' % (len(b) // 2), b))
    while x >> 16: x = (x & 0xFFFF) + (x >> 16)
    return ~x & 0xFFFF
def rahmen(b): s.sendto(b.ljust(60, b'\0'), ('127.0.0.1', VP))
def ip(ziel, mac, proto, h, von=IP):
    i = struct.pack('!BBHHHBBH', 0x45, 0, 20 + len(h), 1, 0, 64, proto, 0) + von + ziel; rahmen(mac + M + b'\x08\x00' + i[:10] + struct.pack('!H', cs(i)) + i[12:] + h)
def tcp(fl, seq, ack, win, data=b'', opt=b'', sp=7007, dp=None, von=IP, zu=None, mac=None):
    h = struct.pack('!HHIIBBHHH', sp, dp or cl['port'], seq & 0xFFFFFFFF, ack & 0xFFFFFFFF, (20 + len(opt)) // 4 << 4, fl, win, 0, 0) + opt + data; zu = zu or cl['ip']
    c = cs(von + zu + struct.pack('!BBH', 0, 6, len(h)) + h); ip(zu, mac or cl['mac'], 6, h[:16] + struct.pack('!H', c) + h[18:], von)
def udp(zu, mac, sp, dp, data, von=IP): ip(zu, mac, 17, struct.pack('!HHHH', sp, dp, 8 + len(data), 0) + data, von)
MSS = b'\x02\x04\x05\xb4'; cl = {}; iss = 1000000; rcv = anf = 0; teile = {}; z = 0; tz = 0; n5 = 0; isss = []; rdmac = None; flut = 0; dhn = 0; lsyn = 0; ports = set(); proben = 0; gefragt = 0
while time.time() - T0 < SEK:
    j = time.time()
    if FALL == 'f' and z == 2 and j - tz > 3: z = 3; log('Fenster wieder offen, die Meldung geht verloren')
    if FALL == 'v' and z == 1 and j - tz > 2 and n5 < 3:
        n5 += 1; tz = j; proben += 1; [lambda: tcp(0x12, iss, rcv, 8192, opt=MSS), lambda: tcp(0x10, iss, rcv, 8192), lambda: tcp(0x04, iss + 0x40000000, 0, 0)][n5 - 1](); log(['SYN/ACK noch einmal', 'Lebenszeichen', 'RST mit falscher Nummer'][n5 - 1])
    if FALL == 'r' and z == 1 and j - tz > 2: z = 2; log('RST mit richtiger Nummer'); tcp(0x04, iss + 1, 0, 0)
    if FALL == 'l' and rdmac and lsyn == 0 and j - tz > 1:
        lsyn = 1; tz = j; log('20 SYN von fremden Adressen')
        for k in range(20): tcp(0x02, 5000 + k, 0, 8192, opt=MSS, sp=4000 + k, dp=2121, von=b'\x0a\x00\x02' + bytes([100 + k]), zu=RD, mac=rdmac); time.sleep(.02)
    if FALL == 'l' and lsyn == 1 and j - tz > 22: lsyn = 2; log('echte Verbindung'); tcp(0x02, 9000, 0, 8192, opt=MSS, sp=3999, dp=2121, zu=RD, mac=rdmac); tcp(0x10, 77, 88, 0, sp=3998, dp=2222, zu=RD, mac=rdmac)
    try: d = s.recv(2000)
    except socket.timeout: continue
    if d[12:14] == b'\x08\x06':
        if d[20:22] == b'\0\1' and (d[38:42] == IP or FALL == 'x' and d[38:42] == RD):
            if d[38:42] == RD: log('ARP-Frage nach der gemerkten Adresse, Absender', '.'.join(map(str, d[28:32])))
            rahmen(d[6:12] + M + b'\x08\x06\0\1\x08\0\x06\x04\0\2' + M + d[38:42] + d[22:32])
        if FALL == 'l' and not rdmac: rdmac = d[6:12]; tz = j
        continue
    if d[12:14] != b'\x08\x00': continue
    n = struct.unpack('!H', d[16:18])[0]; t = d[34:14 + n]; src = d[26:30]
    if d[23] == 17:
        sp, dp = struct.unpack('!HH', t[:4]); q = t[8:]
        if dp == 67:                              # DHCP
            o = q[240:]; op = {}; k = 0
            while k < len(o) and o[k] != 255: op[o[k]] = o[k + 2:k + 2 + o[k + 1]]; k += 2 + o[k + 1]
            typ = op[53][0]; ci = q[12:16]; neu = b'\x0a\x00\x02\x10' if FALL == 'n' and dhn > 1 else RD; log('DHCP', typ, 'ciaddr', '.'.join(map(str, ci)), 'Absender', '.'.join(map(str, src)))
            if FALL == 'x': continue               # der Server schweigt
            erl = {1: 2, 3: 5}[typ]
            if typ == 3: dhn += 1
            if FALL == 'n' and dhn == 2 and typ == 3 and ci != b'\0' * 4: erl = 6; log('NAK')
            r = b'\x02\x01\x06\0' + q[4:8] + b'\0' * 4 + ci + (b'\0' * 4 if erl == 6 else neu) + b'\0' * 8 + q[28:44] + b'\0' * 192 + q[236:240] + bytes([53, 1, erl, 54, 4]) + IP + b'\x01\x04\xff\xff\xff\0\x03\x04' + IP + b'\x06\x04' + IP + b'\x33\x04' + struct.pack('!I', 60) + b'\xff'
            if ci == b'\0' * 4 and erl != 6: udp(b'\xff' * 4, b'\xff' * 6, 67, 68, r.replace(neu, b'\0' * 4, 1))   # Antwort ohne Adresse: darf nicht zaehlen
            udp(ci if ci != b'\0' * 4 and erl != 6 else b'\xff' * 4, d[6:12] if ci != b'\0' * 4 and erl != 6 else b'\xff' * 6, 67, 68, r)
        elif dp == 53:
            gefragt += 1; log('DNS-Frage', q[12:], 'von Port', sp); fr = q[12:]; a = lambda ad: b'\xc0\x0c\0\1\0\1\0\0\0\1\0\4' + ad
            udp(src, d[6:12], 53, sp, q)            # die eigene Frage zurueck (kein Antwortbit)
            udp(src, d[6:12], 53, sp, q[:2] + b'\x81\x80\0\1\0\1\0\0\0\0' + b'\x04boes' + fr[4:] + a(b'\6\6\6\6'))   # andere Frage
            udp(src, d[6:12], 53, sp, q[:2] + b'\x81\x80\0\1\0\1\0\0\0\0' + fr.lower() + a(b'\1\2\3\4'))
        elif dp == 7008:
            log('UDP', len(q), 'Bytes, Rahmen', len(d))
            for k in range(12):
                udp(src, d[6:12], 7008, sp, b'F' * 1000, von=FREMD); udp(src, d[6:12], 7008, sp, b'R' * 1000); time.sleep(.15)
        continue
    if d[23] != 6: continue
    sp, dp, seq, ack, o, fl, win = struct.unpack('!HHIIBBH', t[:16]); data = t[(o >> 4) * 4:]
    if sp in (2121, 2222):                          # Lauscher
        if fl & 4: log('RST von RD2 an Port', dp, 'Nummer', seq); continue
        if dp == 3999 and fl & 2: log('SYN/ACK'); tcp(0x10, 9001, seq + 1, 8192, sp=3999, dp=2121, zu=RD, mac=rdmac)
        if dp == 3999 and fl & 1: tcp(0x11, 9001, seq + 1, 8192, sp=3999, dp=2121, zu=RD, mac=rdmac)
        continue
    if dp != 7007: continue
    if fl & 2: cl = dict(mac=d[6:12], ip=src, port=sp); rcv = anf = (seq + 1) & 0xFFFFFFFF; isss.append(seq); log('SYN'); z = 1; tz = time.time(); tcp(0x12, iss, rcv, 1000 if FALL in 'fz' else 8192, opt=MSS); continue
    if fl & 4: log('RST von RD2'); continue
    log('von RD2: seq +%d, %d Bytes, ack +%d, Flags %02X' % (seq - anf, len(data), ack - iss - 1, fl))
    if n5 and proben and not data and not fl & 1: proben -= 1; log('ANTWORT auf Probe', n5)
    if not data and not fl & 1: continue
    if data: teile[seq] = data
    for q in sorted(teile):
        if q <= rcv: rcv = max(rcv, q + len(teile.pop(q)))
    if fl & 1 and seq + len(data) == rcv: rcv += 1
    if FALL == 'a' and z == 1:
        if rcv - anf >= 1124: z = 2; log('Sammelbestaetigung +%d geht verloren' % (rcv - anf))
        continue
    w = 8192
    if FALL in 'fz' and z in (1, 2): w = 0; rcv = min(rcv, anf + 1000); teile = {}; tz = tz if z == 2 else time.time(); z = 2
    log('  ACK +%d, Fenster %d' % (rcv - anf, w)); tcp(0x10, iss + 1, rcv, w)
    if fl & 1: tcp(0x11, iss + 1, rcv, w)
log('Ende, erhalten', rcv - anf)
