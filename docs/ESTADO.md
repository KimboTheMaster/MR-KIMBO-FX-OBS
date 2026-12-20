# MR. KIMBO FX — estado y QA

## 0.7.2 — Visual Quality Update en desarrollo

- Se agregó el filtro independiente `mkfx_lut` para LUT 3D SDR y se corrigió el nivel de negro del filtro Color.
- Las pruebas D3D11 comprueban orden de canales, rango de entrada, intensidad, alfa y recuperación ante un archivo ausente o incompleto. Se conservan los 22 IDs anteriores.
- Comparación D3D11 entre 0.7.1 y 0.7.2 con una fuente sintética en OBS 33 y RTX 4070. Con Glow a 2.00, dos grises de 180 y 212 pasaron de 255/255 en 0.7.1 a 228/241 en 0.7.2. Blur a radio 8 pasó de 0/32 a 24/8 de alfa en los puntos medidos a 5 y 8 píxeles de un impulso.
- Con Glow y Blur encadenados, una muestra azul con alfa 32 conserva azul 32 en ambos órdenes. La prueba de EASU + RCAS comprueba el mismo comportamiento en el borde y en el interior semitransparente. Siguen pendientes las escenas de producción, HDR y sesiones prolongadas.

## 0.7.1 — Optimization Update

- Rama de desarrollo `feature/fx-0.7.1-optimization`, continuada desde `16dd1534` sobre la base estable `0b2ff65`.
- Compilación x64 con encabezados de OBS 33.0.0. Pruebas D3D11 ejecutadas en una RTX 4070 con OBS 33.0.0 y 33.0.3.
- Las pruebas cargan y renderizan los 22 filtros, comparan las salidas neutras, verifican el alfa y el redimensionado de EASU + RCAS y comprueban que la imagen original siga visible si falta un shader o un uniforme requerido.
- El usuario probó la 0.7.1 en su PC de streaming con RTX 3060 Ti y confirmó que funcionó bien en su uso. Quedan pendientes las mediciones de rendimiento, las sesiones prolongadas y HDR.

## 0.7.0 — estado de la base estable

## Promoción de FSR 1.0 a filtros de uso normal
- Retiradas las etiquetas `(experimental)` de Upscaling, AMD FSR 1.0 EASU y FSR 1.0 RCAS Sharpen.
- Conservados IDs, configuraciones, algoritmos, protección alpha y shaders de la 0.6.3, sin cambios en la matemática GPU.
- OBS 33.0.1: el usuario mostró EASU a 1.25× y RCAS al 50%, con protección alpha activada, sobre una animación transparente y fondo azul oscuro. La imagen permaneció visible y sin fondo opaco.
- Esta promoción elimina una etiqueta de interfaz; no equivale a certificar HDR, carga GPU ni streaming prolongado.
- GitHub Actions debe compilar, ejecutar CTest, generar ZIP e instalador EXE y verificar su instalación en un runner de Windows.



## 0.6.3 — QA visual realizado en OBS 33.0.1
- EASU protege alpha de PNG/WebM con fallback bilinear ponderado por alpha en vecindarios no opacos; RCAS deja el pixel central sin nitidez cuando su vecindario de cinco taps toca alpha.
- Dos opciones `protect_alpha` activadas por defecto, conservando IDs y opciones previas.
- Upscaling omite render GPU cuando la salida no cambia dimensiones.
- CTest prueba 13 casos de limites/bypass y 11 casos RCAS. Pruebas CPU/estaticas de alpha adicionales; no ejecutan shaders.
- Comprobado en OBS real: imagen transparente visible con EASU 1.25× y RCAS 50%, ambas protecciones alpha activadas. Pendiente: comparar alpha ON/OFF, estabilidad 1080p60, rendimiento y HDR.
- [Matriz de QA](FSR-QA-0.6.3.md).

## RCAS independiente: regresión resuelta
- El usuario confirmó en OBS 33.0.1 (captura del 6 nov 2026) que **RCAS sin Upscaling vuelve a mostrar imagen** y se agrega/quita sin bloqueo en 0.6.1.
- La poca diferencia percibida con el control en 2.00 se debía en parte a la escala inversa: 2 stops = menor nitidez; 0 stops = mayor nitidez.

## QA de usuario — 0.6.2 (6 nov 2026)
- [x] OBS 33.0.1 muestra `MR. KIMBO FX | FSR1 RCAS Sharpen` con el nuevo control «Intensidad RCAS (0 = sin efecto, 100 = maxima)».
- [x] Captura confirma **fuente visible con RCAS al 100%**, sin pantalla negra.
- [x] Usuario agrega y quita RCAS, cierra OBS, vuelve a abrirlo y repite la operación; **sin cierres observados**.
- [ ] Comparación visual 0% / 50% / 100% sobre la misma imagen (la captura aportada es solo de 100%).
- [ ] Persistencia del porcentaje tras guardar/reabrir una escena antigua con `sharpness_stops`.
- [ ] Estabilidad durante streaming prolongado y medición GPU/FPS.

## Nuevo 0.6.2
- Control de intensidad RCAS 0–100% con 0% como bypass, 100% como máxima nitidez original.
- Migración de escenas existentes desde `sharpness_stops`, sin cambiar los IDs de filtro.
- Shader GPU sin modificaciones. 11 casos de prueba de intensidad/migración añadidos a CTest.
- **Pendiente:** probar 0%, 50% y 100% en OBS, reabrir escena con ajustes previos y probar EASU + RCAS.


## Verificado en OBS
- 0.4.2: Glow/Bloom, RGB Split/Glitch, Sharpen; añadir/eliminar sin crash.
- 0.4.4: Sharpen, Ruido/Grain, Viñeta, Posterización y Perspectiva 2.5D; añadir/quitar sin crash.
- 0.5.0: siete capturas de OBS 33.0.1 muestran los 4 algoritmos (Nearest/Bilinear/Bicubic/Lanczos2) a escala 2.00x y combinaciones Upscaling + Sharpen + Glow. El usuario confirma añadir, quitar y combinar sin crash. La imagen se amplía y se recorta dentro del lienzo; el Glow 2.00 quema blancos. No equivale a prueba de rendimiento prolongada.

## Hallazgo en OBS 33.0.1 y arreglo 0.6.1
- El usuario confirmó que EASU + RCAS a escala 1.25x muestra imagen y permite agregar/quitar filtros sin cierre.
- **RCAS sin Upscaling producía negro** (captura 3), aunque OBS seguía respondiendo.
- Diagnóstico en libobs 33.0.1: `obs_source_get_width(source)` para fuentes no filtro sigue `get_recurse_width`, que consulta el primer filtro; RCAS leía su propia dimensión inicial 0. Cambiado a `obs_source_get_base_width/height(target)` para usar la entrada real, tanto con fuente directa como filtro anterior.
- CI incluye guardia de regresión de dimensiones, compilación y empaquetado. **El usuario confirmó el arreglo en OBS real.**

## Nuevo en 0.6.0: AMD FSR1
- FSR 1.0 EASU 12 taps como quinto algoritmo del filtro Upscaling.
- FSR1 RCAS 5 taps como filtro independiente para aplicar después del escalado. Evita alterar el camino de render de los filtros existentes.
- Ambos shaders son adaptaciones 32-bit de la matemática del código MIT de AMD FidelityFX FSR1. Conservan el copyright y licencia de AMD.
- EASU utiliza muestras puntuales en lugar de texture gather; RCAS usa math scalar equivalente con divisiones de precisión estándar. La equivalencia visual exacta con AMD aún no está verificada.
- Preserva alpha del centro para RCAS y bilinear para EASU, pero debe comprobarse transparencia real en OBS.
- **EASU + RCAS verificados visualmente en OBS**, con la limitación RCAS solo descrita arriba. CI prueba compilación C, shaders presentes, IDs, dimensiones e instalación en Windows runner sin OBS.

## QA siguiente
1. Respaldar instalación 0.6.0 y cerrar OBS antes de instalar 0.6.1.
2. **RCAS 0.6.2 solo** (sin Upscaling) sobre una fuente duplicada; comprobar 0%, 50%, 100% y reiniciar OBS. Probar después EASU a 1.00x, 1.25x y 1.50x.
3. Añadir FSR1 RCAS Sharpen con 50% de intensidad y confirmar que se aplique **después** del Upscaling en el orden real de procesamiento. Si se recorta, reajustar transform de la fuente o usar menos escala.
4. Confirmar quitar/agregar sin crash, shader log sin errores, transparencia y FPS.
5. Probar EASU + RCAS con video en movimiento y fuente con alpha; evitar Glow 2.00 o Sharpen 2.00 al comparar.

## Pendiente
- Perfiles de calidad, escala de salida encajada, benchmark de GPU y render 1080p60.
- Validar HDR, alpha y consistencia de escala entre filtros.
- Estabilidad prolongada en stream; la ausencia de crash en una prueba breve no certifica estabilidad.

**El instalador no está firmado digitalmente y no equivale a certificación de seguridad.**
