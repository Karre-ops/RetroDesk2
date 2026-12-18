; FREMDMS.COM: steht in den Installationstests als fremder Maustreiber C:\TREIBER\MOUSE.COM (18.12.2026).
; INSTALL braucht nur die Datei, nicht den Treiber: beendet sich sofort.
org 100h
    mov ax,4C00h
    int 21h
