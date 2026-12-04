# Servicios Radio Editor

Editor y grabador de audio multipista para radio, hecho en C++ y pensado para usarse con lector de pantalla (NVDA) y solo con teclado. Estado: prototipo M0/M1 (modelo, motor de mezcla, deshacer, línea de tiempo accesible UIA, audio). No hay versión utilizable todavía.

Licencia: todos los derechos reservados, ver `LICENSE`. El código es visible solo para lectura.

## Probar el prototipo con NVDA
1. En la pestaña Actions, abre la última ejecución "Windows build and accessibility test" y descarga el artefacto `servicios-radio-editor-m0`.
2. Descomprime y ejecuta `servicios_radio_editor.exe`. Abre una ventana con una línea de tiempo: 2 pistas y 3 ítems de ejemplo.
3. Con NVDA activo: Flecha abajo/arriba cambia de pista, flecha derecha/izquierda cambia de ítem. NVDA debe leer, por ejemplo, "Entrevista, inicio 15,0 s, duración 2 min 05,5 s".
