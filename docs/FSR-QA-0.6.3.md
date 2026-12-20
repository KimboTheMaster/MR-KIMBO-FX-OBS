# MR. KIMBO FX 0.6.3 — FSR EASU + RCAS QA

**Estado:** candidato experimental. GitHub Actions compila C y valida contratos
estaticos; **no** ejecuta shaders de OBS. No declarar 1.0 estable sin QA en OBS.

## Cambios de esta version

- EASU: `Proteger bordes transparentes (EASU/WebM/PNG)` (activado por defecto).
  En regiones totalmente opacas mantiene EASU 12 taps. Si uno de los 12
  samples toca alpha menor de 0.999, usa bilinear con ponderacion alpha
  para evitar que el RGB invisible contamine el borde. Alpha de salida
  se interpola; no inventa detalles en transparencias.
- RCAS: `Proteger bordes transparentes (WebM/PNG)` (activado por defecto).
  En los pixeles cuyo vecindario de cinco taps toca alpha menor de 0.999,
  deja RGBA del pixel central intacto; en regiones opacas usa RCAS original.
- Upscaling a escala 1.00x, o fuente demasiado grande para escalar,
  ahora omite el pase GPU. No confundir con una mejora de calidad a 1x.
- IDs de filtro, claves de escala/algoritmo y porcentaje RCAS conservados.
  Escenas antiguas se mantienen; las opciones nuevas usan default activado.
- Limite de salida vigente: 3072 px por lado y 5.5 MP.
- **No es una implementacion HDR validada** ni una prueba de fidelidad
  pixel a pixel contra AMD. Alpha guard es una extension de OBS al algoritmo.

## Matriz de pruebas manuales en OBS 33.0.1 Windows x64

Trabajar en una **coleccion de escenas duplicada** y conservar instalador 0.6.2.

| Caso | Ajustes | Resultado esperado |
|---|---|---|
| Identidad | EASU 1.00x | Imagen original; sin pase de upscaling |
| Escalado | EASU 1.25x y 1.50x | Imagen visible, sin crash, dimensiones ampliadas |
| Limite | Fuente 1920x1080 a 2.00x | Salida limitada a 3072x1728 |
| RCAS solo | 0%, 50%, 100% | Imagen visible; 0% pasa original |
| Cadena | EASU y RCAS | RCAS despues de EASU en procesamiento real |
| Transparencia | PNG/WebM con alpha | Guard ON: sin halos de RGB invisible, bordes suaves |
| Compatibilidad | Guard OFF en ambos | Comportamiento anterior en zonas transparentes |
| Persistencia | Guardar y reiniciar OBS | Escala, RCAS y protect_alpha conservados |
| Estabilidad | 1080p60 por 30 minutos | Sin cuelgues, sin errores shader en log |
| Rendimiento | Guard ON/OFF | Anotar GPU y tiempo de render; comparar |

### Prueba rapida de alpha

Usar PNG/WebM que **realmente tenga transparencia**, no video con fondo negro
opaco. Colocarlo sobre fondo de color contrastante, ampliar al 125% y comparar
guard ON/OFF. La proteccion prioriza evitar halos: cerca de bordes puede ser
menos nitido que el RCAS sin proteccion.

### Criterios para eliminar la etiqueta experimental

1. Cero errores de compilacion shader en OBS y sin imagen negra con RCAS solo.
2. QA alpha con PNG y WebM reales, incluyendo cambios de escena y reorden.
3. Prueba 1080p60 prolongada con metrica de GPU/frames perdidos.
4. Confirmar HDR/SDR o documentar incompatibilidad; comparar EASU con AMD
   en un conjunto de imagenes de referencia.

Si falla: volver a instalador 0.6.2 y adjuntar el log de OBS.
