# MR. KIMBO FX
Plugin nativo de filtros GPU para **OBS Studio 33 (Windows x64)**. Compilación e instalador automáticos mediante GitHub Actions.

## 0.7.2 — Visual Quality Update en desarrollo

- **LUT 3D** acepta archivos `.cube` SDR con interpolación trilineal y tamaños de 2 a 65. El filtro conserva el alfa, admite intensidad de 0 a 100% y deja visible la fuente si la LUT está incompleta o falta.
- **Color** conserva el negro al cambiar gamma. Aplica los ajustes a los colores visibles y mantiene la transparencia, con paso directo en ajustes neutros.
- **Glow / Bloom** suaviza la entrada del resplandor y limita el brillo añadido según cuánto margen queda en las altas luces. **Blur** añade muestras intermedias a radios mayores de 2 px para que el desenfoque disminuya de forma gradual.
- **Upscaling y RCAS** mantienen el color proporcional al alfa al combinar filtros. EASU reutiliza el centro de su kernel cuando interpola un borde transparente.

## 0.7.1 — Optimization Update

- Glow, Blur, Sharpen y RGB Split omiten el render intermedio con ajustes neutros. Glow usa una muestra a radio cero y Blur agrupa las contribuciones de su kernel de nueve muestras.
- Se conservan los 22 IDs, las claves de las escenas y la protección alfa de FSR. Se corrigió la compilación D3D11 de VHS, CRT y Líneas de escaneo.
- Los paquetes `MR_KIMBO_FX_0_7_1_SETUP.exe` y `MR_KIMBO_FX_0_7_1_WINDOWS.zip` se generan en el flujo de Windows. Actions conserva el artefacto durante siete días.
- CTest incluye regresiones de render D3D11, recuperación ante shaders faltantes o incompletos, escalado y migración de configuraciones. Las pruebas D3D11 requieren que el entorno pueda iniciar el dispositivo de OBS.

## 0.7.0 — FSR 1.0 sin etiquetas experimentales
- **Filtros visibles:** `MR. KIMBO FX | Upscaling` y `MR. KIMBO FX | FSR 1.0 RCAS Sharpen`. El algoritmo se presenta como `AMD FSR 1.0 EASU`.
- **Compatibilidad:** se conservan los IDs `mkfx_upscale` y `mkfx_fsr_rcas`, las claves de configuración, el control RCAS 0–100% y la protección de bordes transparentes. Las escenas existentes no necesitan recrear filtros.
- **Funcionamiento:** EASU + RCAS y la transparencia WebM/PNG se observaron funcionando juntos en OBS 33.0.1 con las capturas de prueba del 6 de noviembre de 2026.
- **Uso:** filtro Upscaling con EASU (por ejemplo, 1.25×) y filtro RCAS después en la cadena de procesamiento (por ejemplo, 50%). A escala 1.00× se evita el escalado innecesario; RCAS a 0% hace bypass.
- **Límites conocidos:** no se ha certificado HDR ni estabilidad durante sesiones prolongadas a 1080p60. La compilación de CI no ejecuta shaders en OBS. El instalador no tiene firma digital.
- **Entrega:** el workflow de Windows genera `MR_KIMBO_FX_0_7_0_INSTALLER` y `MR_KIMBO_FX_0_7_0_WINDOWS` en los artifacts de GitHub Actions.

## 0.6.3 — FSR alpha guard + GPU identity bypass (historial)
- **EASU:** opcion para proteger bordes transparentes de PNG/WebM (activada por defecto). Si el kernel toca alpha, usa bilinear ponderado por alpha en vez de introducir halos desde RGB invisible. El kernel EASU original se conserva en zonas opacas.
- **RCAS:** opcion independiente de proteccion alpha (activada por defecto). Evita aplicar nitidez a los cinco taps que tocan transparencia; conserva el pixel original en esos bordes.
- **Upscaling 1.00x:** evita gastar un pase GPU cuando la resolucion de salida es igual a la entrada (incluye fuentes 4K que exceden el limite de escalado).
- Se conservan los **IDs de filtros y valores guardados**; hay tests C y pruebas CPU/estaticas de alpha en CI.
- **Aun experimental:** el build de GitHub Actions no valida visualmente shaders, HDR, transparencia ni estabilidad prolongada en OBS.
- [Matriz de pruebas OBS 0.6.3](docs/FSR-QA-0.6.3.md).

## 0.6.2 — Control de nitidez RCAS 0–100%
- Nuevo control **Intensidad RCAS (0 = sin efecto, 100 = máxima)**: 0% pasa la imagen original sin procesarla; 100% equivale al antiguo valor 0 stops (máxima nitidez). A diferencia del control anterior, subir el valor ahora aumenta la fuerza.
- **Escenas existentes compatibles:** si tenían `sharpness_stops` guardado, el filtro migra el valor a porcentaje manteniendo su fuerza (0 stops → 100%, 1 stop → 50%, 2 stops → 25%).
- El shader RCAS no se modifica, para evitar regresiones en el render que ya funciona. Nuevas pruebas unitarias comprueban 11 casos de intensidad y migración.
- El usuario confirmó que RCAS independiente **ya muestra imagen** en OBS 33.0.1 y puede agregarse/quitarse sin crash con 0.6.1. **La 0.6.2 todavía requiere validación visual.**

## 0.6.1 — Corrección RCAS independiente
- Corregido un fallo confirmado en OBS 33.0.1: **RCAS solo mostraba pantalla negra**, mientras EASU + RCAS mostraban imagen.
- Causa: `obs_source_get_width(target)` consultaba recursivamente las dimensiones del primer filtro del origen; con RCAS solo se leía a sí mismo antes de conocer su tamaño (0). Ahora usa `obs_source_get_base_width/height(target)`, que corresponde al tamaño de entrada del filtro.
- El arreglo preserva el orden y los IDs de filtros, shaders y opciones. **Confirmado visualmente por el usuario en OBS 33.0.1**; las pruebas automatizadas por sí solas no ejecutan OBS ni prueban shaders.

## 0.6.0 — FSR 1.0 EASU + RCAS experimental
- **20 filtros visuales anteriores** sin cambios en sus IDs ni valores guardados.
- En **Upscaling (experimental)**, nuevo algoritmo **AMD FSR 1.0 EASU**: 12 muestras, reconstrucción espacial adaptativa a bordes y deringing.
- Nuevo filtro separado **FSR1 RCAS Sharpen (experimental)**: nitidez adaptable de 5 muestras, control 0–2 stops (0 más fuerte). Para usar el par EASU + RCAS, encadena ambos filtros y verifica que RCAS procese la salida ampliada.
- La implementación es un port 32-bit scalar de la matemática de [AMD FidelityFX FSR1](https://github.com/GPUOpen-Effects/FidelityFX-FSR/blob/master/ffx-fsr/ffx_fsr1.h). Los shaders incluyen el aviso MIT; licencia en `third_party/AMD-FSR1-LICENSE.txt`.
- Los algoritmos Nearest, Bilinear, Bicubic y Lanczos2 de 0.5.0 siguen disponibles.
- **No incluye NVIDIA NIS ni FSR temporal, DLSS, FSR 2/3/4.**
- Escalado limitado a 3072 px por lado y 5.5 MP; fuentes superiores no se escalan. El filtro cambia dimensiones; al subir a 2x puede recortarse por el lienzo de OBS.

## QA y advertencias
- 0.5.0: el usuario probó los cuatro modos, combinó Upscaling + Sharpen + Glow, añadió y quitó sin cierres observados (7 capturas).
- **0.6.0 se probó en OBS 33.0.1:** EASU y RCAS juntos mostraron imagen, y el usuario pudo añadir y quitar filtros sin cierres. RCAS usado solo produjo pantalla negra; el arreglo de 0.6.1 **fue validado visualmente por el usuario**.
- GitHub Actions compila DLL y comprueba el instalador, **no ejecuta los shaders en OBS**. Ante errores, consulta el log y conserva la versión anterior.
- RCAS se distribuye como filtro independiente para no introducir un render intermedio nuevo que pudiera romper escenas. Validar el orden y dimensiones de filtros en OBS.
- EASU usa point sampling en vez de gather4; pendiente comparación visual pixel a pixel con AMD, especialmente alpha y bordes. No se ha validado HDR.

[Estado y precauciones](docs/ESTADO.md) · [FSR y NIS roadmap](https://github.com/KimboTheMaster/MR-KIMBO-FX/issues/1)
