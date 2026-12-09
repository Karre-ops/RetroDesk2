; A20AUS.COM: A20 ueber Port 92h abschalten (wie unter RD2 auf Michas Rechner), test/usb.sh (09.12.2026)
org 100h
    in   al,92h
    and  al,0FCh
    out  92h,al
    ret
