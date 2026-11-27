# Diseño: Moto G60s como webcam por USB

Fecha: 2026-11-27 · Estado: **aprobado** · Tamaño: proyecto

## 1. Qué se quiere y por qué

Usar un Moto G60s (LineageOS, Android posterior a 11) como webcam de una PC con Windows 11, para videochat en el navegador (OmeTV).

Pedido por el usuario:

- Aplicación propia, en el celular y en la PC.
- La máxima calidad que ofrezca el celular.
- Estrictamente por USB, con el menor retraso y la menor pérdida de datos.
- Que Windows y el navegador la detecten como una webcam.
- Sin tener que instalar ni configurar OBS.

## 2. Objetivos y límites

**Se considera terminado cuando:**

1. La cámara aparece en la lista de cámaras de Chrome/Edge y funciona en OmeTV.
2. Transmite a 1080p y 30 fps durante 30 minutos sin cortes.
3. Ofrece las resoluciones y fps superiores que el celular permita usar (hasta 4K), comprobados en el equipo.
4. El retraso entre la realidad y la vista previa del navegador es menor de 150 ms (meta propuesta, hay que medirla).
5. Tras la primera instalación, basta con conectar el cable y abrir los dos programas.
6. Si se desconecta el cable, se reconecta solo al volver a conectarlo.

**Fuera de alcance (propuesta):**

- Audio. Crear un micrófono virtual en Windows requiere un controlador aparte. Se usa el micrófono de la PC.
- WiFi o cualquier conexión que no sea USB.
- iPhone, macOS, Linux y Windows 10.
- Filtros, fondos virtuales, grabación y publicación en tiendas.

**Sería un fracaso si:** el navegador no la detecta, el retraso se acumula con el tiempo, o hay que configurar algo a mano en cada uso.

## 3. Restricciones

| Tema | Dato |
|---|---|
| PC | Windows 11 Pro, compilación 26200; NVIDIA RTX 5050 y gráficos AMD |
| Herramientas presentes | JDK 17 y Git |
| Herramientas ausentes | Visual Studio, Windows SDK, Android Studio, Android SDK, adb, CMake |
| Disco | C: 18 GB libres; E: 582 GB libres |
| Celular | Moto G60s, Helio G95, USB 2.0 |
| Calidad en el otro extremo | El navegador y el sitio deciden la resolución que envían; normalmente la reducen |

Las fichas indican hasta 4K a 30 fps. **Falta comprobar** qué permite usar LineageOS a una app.

## 4. Enfoques considerados

| Enfoque | A favor | En contra |
|---|---|---|
| 1. Programa en la PC + motor de cámara de scrcpy | Mucho menos trabajo | Menos control de la cámara; depende de un proyecto ajeno |
| **2. App Android + programa en la PC (elegido)** | Control total de cámara, calidad e interfaz | Dos programas y la conexión entre ambos |
| Modo webcam nativo de Android | Sin programar | Depende del sistema de cada equipo; no es una app propia |

Se recomendó el 1. **El usuario eligió el 2** para tener todo propio.

## 5. Diseño (decisiones propuestas por Claude, corregibles)

```
Moto G60s                                  PC con Windows 11
cámara → codificador H.264 → app ══USB══> programa → decodificador
                              <══ controles ══            │
                                                   cámara virtual → navegador
```

### 5.1 App del celular (Kotlin)

- Cámara con la API Camera2; compresión H.264 por hardware, sin fotogramas B y con tasa de bits alta y ajustable.
- Solo ofrece las combinaciones de cámara, resolución y fps que el equipo declare. Cada una se prueba antes de darla por buena.
- Pantalla mínima: estado de la conexión, calidad actual y botón de iniciar y detener.
- Sigue transmitiendo con la pantalla apagada, mediante un servicio en primer plano, para reducir consumo y calor.

H.264 en lugar de H.265 porque Windows lo decodifica sin complementos.

### 5.2 Conexión USB

- Mediante `adb`, incluido con el programa de la PC. Requiere activar la depuración USB y autorizar la PC una vez.
- La app solo acepta conexiones que lleguen por `adb`, no de otras apps del celular.
- Video hacia la PC; controles y capacidades en ambos sentidos. Ambos programas comparan la versión del protocolo.
- El cable garantiza la entrega de los datos. Para que el retraso no se acumule, si algún lado se atrasa se descartan fotogramas y se pide un fotograma clave para continuar.

Alternativas descartadas: el modo accesorio USB evita la depuración, pero es bastante más complejo y requiere un controlador; el anclaje de red por USB obliga a activarlo cada vez y puede alterar la conexión a internet de la PC.

### 5.3 Programa de la PC (C++)

- Una ventana con vista previa y controles: cámara frontal o trasera, resolución, fps, calidad, rotar, espejo, zoom, exposición, enfoque automático o fijo, linterna. Los controles que el celular no admita aparecen desactivados.
- Indicadores de fps recibidos, tasa de bits y fotogramas descartados.
- Decodificación por hardware con Media Foundation en modo de baja latencia.
- Recuerda la última configuración. La primera vez usa la cámara frontal a 1080p y 30 fps.
- Rotar y espejo se aplican a lo que recibe el navegador.

### 5.4 Cámara virtual

- Función `MFCreateVirtualCamera` de Windows 11, con una fuente de video propia (DLL en C++) que recibe los fotogramas del programa por memoria compartida.
- Instalarla pide permisos de administrador una sola vez.
- Aparece mientras el programa de la PC está abierto.
- Ofrece 1080p, 720p y 480p, y además 1440p o 4K si el celular las permite. La lista no cambia mientras el programa está abierto; si el video del celular tiene otro tamaño, se ajusta sin deformarlo.
- Si no hay señal, muestra una imagen fija que lo indica.
- Pensada para el celular en horizontal; los controles de rotación cubren otras posiciones.

## 6. Orden de construcción

Primero lo que podría obligar a cambiar el diseño.

| Etapa | Qué se hace | Se aprueba si |
|---|---|---|
| 0 | Instalar herramientas en E: | Compilan un programa de prueba de PC y una app vacía |
| 1 | Cámara virtual con imagen de prueba | Chrome, Edge y OmeTV la listan y muestran la imagen |
| 2 | App que mide las capacidades del celular | Lista real de resoluciones y fps |
| 3 | Video por USB de punta a punta | 1080p a 30 fps visible en el navegador |
| 4 | Controles, calidades altas y reconexión | Objetivos 3, 4 y 6 |
| 5 | Instalador y prueba prolongada | Objetivos 2 y 5 |

## 7. Riesgos

| Riesgo | Qué se haría |
|---|---|
| El navegador no lista la cámara virtual | Cambiar a un filtro DirectShow (se decide en la etapa 1) |
| OmeTV rechaza o restringe cámaras virtuales | Detectarlo en la etapa 1 y revisar sus reglas antes de seguir; no se intentará eludir sus controles |
| LineageOS no expone 4K o más de 30 fps | Usar la mejor combinación disponible |
| Calor en sesiones largas | Bajar tasa de bits o resolución |
| Falta espacio en C: | Instalar herramientas y proyecto en E: |

## 8. A criterio de quien construya

Formato exacto del protocolo, biblioteca para la ventana, tasas de bits por defecto, sistema de compilación, diseño visual y formato del instalador.
