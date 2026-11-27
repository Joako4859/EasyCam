# Logo e interfaz minimalista: plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Poner el logo A y la interfaz minimalista aprobada en el programa de la PC y en la app del celular, sin perder funciones.

**Architecture:** La disposición, los clics, el teclado y los textos de estado pasan a funciones puras con pruebas (C++ `ui_model`, Kotlin `ScreenModel`). Una capa de dibujo con Direct2D y DirectWrite sustituye a los controles de Windows; `Controller`, `Session` y `Pipeline` no cambian su comportamiento.

**Tech Stack:** C++20, Win32, Direct2D, DirectWrite, CMake y CTest; Kotlin y vistas de Android sin bibliotecas.

**Spec:** `docs/diseno-interfaz.md`

## Global Constraints

- Colores: fondo `#0F1115`, superficie `#181B22`, líneas `#2A2F3A`, texto `#E8EAF0`, secundario `#A0A8BA`, acento `#6F4EF2`, correcto `#4ADEA8`.
- Textos visibles en español.
- Sin descargas ni dependencias nuevas.
- Ventana de 960×600 unidades a 96 ppp, no redimensionable.
- Comandos: `sh scripts/test.sh all` (desde `E:\webcam-usb`).

## Review Focus

1. Exposición con rango negativo: el control debe empezar en su sitio (0 en el centro) (Tarea 2).
2. Escalado de Windows al 125 % o 150 %: los clics deben caer sobre lo dibujado (Tarea 3).
3. Cámara sin linterna, enfoque fijo o zoom: atenuado, no responde y el teclado lo salta (Tarea 2).
4. Error del celular seguido de video recuperado: el mensaje desaparece (Tarea 2).
5. Arrastrar un control y soltar fuera de la ventana: no se queda pegado y la calidad se aplica una sola vez (Tarea 3).

---

### Task 1: Logo e iconos

**Files:** Create: `tools/make-icon.ps1`, `pc/app/app.ico` (generado), `pc/app/app.rc`, `android/app/src/main/res/{drawable/ic_launcher_foreground.xml,mipmap-anydpi-v26/ic_launcher.xml,values/colors.xml}`, `pc/tests/icon_test.cpp`; Modify: `pc/CMakeLists.txt`, `AndroidManifest.xml`, `StreamService.kt` (icono de la notificación).

**Interfaces:** Produces: recurso de icono con identificador `1` en `webcam-usb.exe`; `@mipmap/ic_launcher`.

Geometría en un lienzo de 64: cuadrado radio 15 `#6F4EF2`; aro centro (32,27) radio 15, trazo 5 blanco; punto radio 5; base: línea (32,42)–(32,52) y (22,53)–(42,53), trazo 5, extremos redondos.

- [ ] **Step 1: Prueba** `icon_test`: carga el `.exe` con `LoadLibraryExW(..., LOAD_LIBRARY_AS_DATAFILE)`; `CHECK(FindResourceW(m, MAKEINTRESOURCEW(1), RT_GROUP_ICON))`; el grupo tiene tamaños 16, 24, 32, 48, 64, 128 y 256.
- [ ] **Step 2:** Ejecutar. Esperado: falla.
- [ ] **Step 3:** `make-icon.ps1` dibuja con System.Drawing cada tamaño y escribe el `.ico` con entradas PNG. Icono adaptativo de Android con fondo `#6F4EF2` y la misma figura.
- [ ] **Step 4:** `sh scripts/test.sh all`. Esperado: pasa. Revisar a la vista el PNG de 256.
- [ ] **Step 5:** Commit `feat: logo and icons`.

---

### Task 2: Modelo de la interfaz de la PC

**Files:** Create: `pc/app/ui_model.{h,cpp}`, `pc/tests/ui_model_test.cpp`; Modify: `pc/app/controller.{h,cpp}`.

**Interfaces:** Produces:

```cpp
enum class Element { None, Camera, Rotate, Mirror, Settings, Resolution, Fps, Zoom, Exposure, Quality, Focus, Torch };
struct Box { float x, y, w, h; bool Contains(float px, float py) const; };
struct Layout { Box header, preview, panel; std::vector<std::pair<Element, Box>> items; };
Layout ComputeLayout(float width, float height, bool panelOpen);   // unidades de 96 ppp
Element HitTest(const Layout&, float x, float y);
Box TrackOf(const Box& item);                                       // riel de un control deslizante
int SliderValue(const Box& track, float x, int min, int max);
float SliderX(const Box& track, int value, int min, int max);
Element NextFocus(const Layout&, Element current, bool backwards, const std::function<bool(Element)>& enabled);
struct ViewInput { LinkState link; bool videoRecent; std::wstring phoneError, cameraError; bool needsRestart; };
struct ViewStatus { std::wstring pill; bool good; std::wstring overlay, banner; };
ViewStatus DescribeView(const ViewInput&);
// en Controller:
std::optional<std::string> NextCamera() const;                      // la siguiente con modos, en círculo
```

- [ ] **Step 1: Pruebas:**
  - Cerrado: `items` son `Camera, Rotate, Mirror, Settings`; la vista previa ocupa ≥ 60 % del área 960×600; todo dentro de la ventana y sin solaparse.
  - Abierto: 11 elementos; la vista previa no solapa el panel; sigue en 16:9 (±1 %).
  - `HitTest` en el centro de cada elemento lo devuelve; en (2,2) devuelve `None`.
  - `SliderValue`: borde izquierdo → `min`, derecho → `max`, fuera se recorta; `SliderX(track, 0, -12, 12)` es el centro; `SliderValue(SliderX(v)) == v` para todo v de −12 a 12; `min == max` no divide por cero.
  - `NextFocus` recorre en orden, salta los deshabilitados, da la vuelta y funciona hacia atrás; ninguno habilitado → `None`.
  - `DescribeView`: conectado con video → `"Conectado"`, `good`, sin texto encima; `NoDevice` → `"Sin conexión"` y `"Conecta el celular por USB con la depuración USB activada."`; los demás estados usan los textos actuales de la ventana; `phoneError="x"` sin video → `"Celular: x"`; con video → vacío; `cameraError` tiene prioridad; `needsRestart` → banner `"Reinicia el programa para ofrecer más calidad en la cámara."`.
  - `NextCamera` con dos cámaras alterna; con una → vacío; salta las que no tienen modos.
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** Commit `feat: ui model`.

---

### Task 3: Ventana nueva

**Files:** Create: `pc/app/renderer.{h,cpp}`; Modify: `pc/app/window.cpp`, `pc/CMakeLists.txt` (enlazar `d2d1 dwrite dwmapi`).

**Interfaces:** Consumes: Task 2. Produces:

```cpp
struct SliderView { int min, max, value; std::wstring text; };
struct UiState { bool panelOpen; Element focus, hover; bool focusVisible; ViewStatus status; std::wstring resolution, fps, stats;
                 SliderView zoom, exposure, quality; bool mirror, focusLocked, torch; std::function<bool(Element)> enabled; };
class Renderer { public: bool Create(HWND); void Resize(UINT, UINT, float dpi);
  void SetPreview(const uint32_t* bgra, uint32_t w, uint32_t h); void Draw(const Layout&, const UiState&); };
```

Comportamiento: Cámara, Girar, Espejo y Ajustes según el diseño; Resolución y Fotogramas abren un menú emergente; zoom y exposición se envían al arrastrar; calidad solo al soltar; captura del ratón durante el arrastre y `WM_CAPTURECHANGED` lo termina; coordenadas divididas por `dpi/96`; Tab, Mayús+Tab, Espacio, Intro, flechas y Esc (cierra Ajustes); barra de título oscura (`DWMWA_USE_IMMERSIVE_DARK_MODE`); si se pierde el dispositivo gráfico (`D2DERR_RECREATE_TARGET`) se vuelve a crear; se conservan instancia única, ajustes guardados y el orden de cierre.

- [ ] **Step 1:** Implementar `renderer` y reemplazar los controles en `window.cpp`.
- [ ] **Step 2:** `sh scripts/test.sh pc`. Esperado: pasa.
- [ ] **Step 3:** Abrir el programa, capturar la ventana con la vista previa tapada, con Ajustes cerrado y abierto, y compararla con el diseño.
- [ ] **Step 4:** Automatizar clics y teclas sobre la ventana y comprobar en el celular (`dumpsys media.camera`) y en el bus: cambio de cámara, giro, zoom, exposición, calidad (un solo reinicio por arrastre) y resolución.
- [ ] **Step 5:** Commit `feat: minimalist window`.

---

### Task 4: Pantalla del celular

**Files:** Create: `android/.../ScreenModel.kt`, `ScreenModelTest.kt`; Modify: `MainActivity.kt`, tema en `AndroidManifest.xml`.

**Interfaces:** Produces:

```kotlin
enum class Action { MEASURE, START, STOP, NONE }
data class Screen(val title: String, val live: Boolean, val button: String, val action: Action, val detail: String, val showRemeasure: Boolean)
fun screenFor(running: Boolean, measuring: Boolean, measured: Boolean, state: String): Screen
```

- [ ] **Step 1: Pruebas:** sin medir → botón `"Medir cámara"`, `MEASURE`, sin volver a medir; medido y detenido → `"Detenido"`, `"Iniciar"`, `START`, con volver a medir; `state="Transmitiendo 1920x1080 a 30 fps"` → título `"Transmitiendo"`, `live`, `"Detener"`, detalle `"1080p · 30 fps"`; `"3840x2160"` → `"2160p · 30 fps"`; `"Esperando a la PC"` en marcha → ese título, no `live`, `"Detener"`; midiendo → `"Midiendo…"`, `NONE`; detenido con `"No se pudo iniciar: x"` → detalle con ese texto.
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** Nueva pantalla: fondo oscuro, botón circular, resultado de la medición solo mientras se mide. Se mantienen los permisos y el bloqueo de medir mientras transmite.
- [ ] **Step 4:** Instalar en el celular y comparar a la vista con una captura.
- [ ] **Step 5:** Commit `feat: minimalist phone screen`.

---

### Task 5: Empaquetar y entregar

**Files:** Modify: `README.md`, `docs/results-final.md`.

- [ ] **Step 1:** Actualizar el manual (botones y Ajustes); `sh scripts/test.sh all`; `installer\package.ps1`.
- [ ] **Step 2:** El usuario reinstala con `install.ps1` y confirma el icono, la ventana y la app.
- [ ] **Step 3:** Commit `docs: new interface`.
