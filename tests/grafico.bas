10 REM ======================================================================
20 REM  PRUEBA 3: GRAFICOS CGA Y SONIDO (GW-BASIC 3.23 + SDL2)
30 REM  Verifica: SCREEN 1, PSET, PRESET, LINE B/BF, CIRCLE, PAINT, DRAW, PLAY
40 REM ======================================================================
50 SCREEN 1: COLOR 1,1: CLS
60 REM --- Marco exterior y barra inferior rellena ---
70 LINE (0,0)-(319,199),3,B
80 LINE (4,172)-(315,195),2,BF
90 REM --- Cielo estrellado con PSET y borrado puntual con PRESET ---
100 FOR I%=1 TO 60
110   X%=10+INT(RND(1)*300): Y%=8+INT(RND(1)*155)
120   PSET (X%,Y%),3
130 NEXT I%
140 PSET (20,20),3: PRESET (20,20)
150 REM --- Sol / Planeta con CIRCLE y relleno PAINT ---
160 CIRCLE (250,48),26,1
170 PAINT (250,48),2,1
180 CIRCLE (250,48),34,3,-0.6,-2.5,0.35
190 REM --- Paisaje vectorial con DRAW ---
200 DRAW "BM40,168 C3 U45 R30 F15 G15 D30 L30"
210 DRAW "BM55,168 C1 U22 R14 D22"
220 DRAW "BM120,145 C3 E25 F25 L50"
230 PAINT (120,135),1,3
240 REM --- Musica MML y efectos de sonido ---
250 SOUND 440,3: SOUND 660,3: SOUND 880,4
260 PLAY "T140 O4 L8 C D E F G4 E4 C4"
270 REM --- Esperar tecla o cierre de ventana ---
280 K$=INKEY$: IF K$="" THEN 280
290 SCREEN 0: CLS: COLOR 7,0: PRINT "Prueba grafica SCREEN 1 completada."
300 END
