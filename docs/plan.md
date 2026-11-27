# Webcam USB: plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Usar un Moto G60s como webcam de Windows 11, solo por USB, visible en Chrome, Edge y OmeTV sin OBS.

**Architecture:** Una app Android captura con Camera2, comprime en H.264 y envía por un socket local que la PC alcanza con `adb forward`. Un programa C++ decodifica, aplica rotación y espejo, y escribe fotogramas NV12 en un archivo mapeado en memoria. Una DLL registrada como cámara virtual los lee y los entrega a Windows.

**Tech Stack:** C++20, Media Foundation, Win32, CMake y CTest; Kotlin, Camera2, MediaCodec, Gradle; adb; PowerShell.

**Spec:** `diseno-webcam-usb.md` (la Tarea 1 lo copia a `E:\webcam-usb\docs\`).

## Global Constraints

- PC: Windows 11, compilación mínima 22000. Celular: `minSdk 31`, `compileSdk 36`, `targetSdk 36`.
- Proyecto en `E:\webcam-usb`; herramientas en `E:\dev-tools`.
- Android Gradle Plugin 9.5.1 (confirmar en el repositorio Maven de Google que es estable; si no, la última 9.5.x estable), Gradle 9.9.2, JDK 17, Build Tools 36.0.0. Kotlin integrado de AGP 9, sin el plugin `org.jetbrains.kotlin.android`.
- Solo USB. Sin WiFi, sin audio, sin OBS.
- Paquete Android `dev.webcamusb`; socket abstracto `webcamusb`; espacio de nombres C++ `wcu`.
- Nombre de la cámara: `Webcam USB`. CLSID: `{8F3B6C21-5D4A-4E7F-9B1A-2C6D7E8F9A10}`. Vida `Session`, acceso `CurrentUser`.
- Valores iniciales: cámara frontal, 1920×1080, 30 fps.
- Textos visibles en español.
- Enlazar estáticamente el runtime de C++ (`/MT`) en el programa y la DLL.
- Antes de descargar o instalar cualquier cosa, decir al usuario qué, de dónde y cuánto ocupa, y esperar su sí. Las ventanas de administrador (UAC), las licencias y la autorización de depuración USB las acepta el usuario.
- Dependencias externas permitidas: Windows SDK, JUnit 4, platform-tools y el código del ejemplo [VCamSample](https://github.com/smourier/VCamSample) (MIT, conservar el aviso).
- No intentar eludir controles de OmeTV ni de ningún sitio.

## Review Focus

1. Se desconecta el cable a mitad de un mensaje: sin bloqueos; imagen "SIN SEÑAL" en menos de 2 s y reconexión sola (Tarea 7).
2. Hay un dispositivo adb por WiFi, un emulador o uno sin autorizar: nunca se conecta por red y se explica qué falta (Tarea 7).
3. Llega una longitud corrupta o enorme: se cierra la conexión sin reservar esa memoria (Tarea 4).
4. La cámara virtual lee mientras se escribe, o el programa muere o el archivo no existe: nunca un fotograma mezclado; "SIN SEÑAL" (Tarea 2).
5. Cambia la resolución en plena transmisión, o 1080p se codifica como 1088: sin franjas verdes ni cierres (Tarea 8).

## Estructura de archivos

```
E:\webcam-usb\
  docs\            diseño, plan, resultados de pruebas
  scripts\         env.ps1
  protocol\        PROTOCOL.md, vectors\*.hex
  pc\              CMakeLists.txt, CMakePresets.json
    common\        framebus, image, protocol
    vcam\          DLL de la cámara virtual
    app\           adb, session, decoder, pipeline, settings, window, main
    tests\         check.h, *_test.cpp
  android\app\src\main\java\dev\webcamusb\
  android\app\src\test\java\dev\webcamusb\
  installer\       install.ps1, uninstall.ps1, package.ps1
```

Comandos usados en todo el plan (desde `E:\webcam-usb`, tras `. .\scripts\env.ps1`):

- **PC:** `cmake --preset x64 -S pc`, luego `cmake --build pc\build --config Release`, luego `ctest --test-dir pc\build -C Release --output-on-failure`
- **Android:** `.\android\gradlew.bat -p android testDebugUnitTest assembleDebug`

---

### Task 1: Herramientas y esqueleto del proyecto

**Files:** Create: `scripts/env.ps1`, `.gitignore`, `pc/CMakeLists.txt`, `pc/CMakePresets.json`, `pc/tests/check.h`, `pc/tests/smoke_test.cpp`, proyecto `android/` con `MainActivity.kt` vacía, `docs/`.

**Interfaces:** Produces: `CHECK(expr)` y `int check_result()` en `check.h` (sin bibliotecas de pruebas); función CMake `wcu_add_test(name sources...)`; los dos comandos de arriba.

- [ ] **Step 1:** Presentar al usuario la lista de descargas y pedir permiso.
- [ ] **Step 2:** Instalar Visual Studio Build Tools 2022:

```powershell
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override "--passive --wait --norestart --nocache --installPath E:\dev-tools\vs2022 --path shared=E:\dev-tools\vs-shared --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.CMake.Project --add Microsoft.VisualStudio.Component.Windows11SDK.26100 --includeRecommended"
```

Parte del SDK puede ir a C: de todos modos; comprobar que queden al menos 5 GB libres.

- [ ] **Step 3:** Descargar en `E:\dev-tools` las "Command line tools" de https://developer.android.com/studio y Gradle de https://services.gradle.org/distributions/gradle-9.9.2-bin.zip. Verificar cada SHA-256 contra la página oficial (`Get-FileHash`). Con `sdkmanager`, instalar `platform-tools`, `platforms;android-36`, `build-tools;36.0.0`.
- [ ] **Step 4:** `env.ps1` define `JAVA_HOME`, `ANDROID_HOME`, `GRADLE_USER_HOME=E:\dev-tools\gradle-home` y agrega `cmake` y `adb` al `PATH`.
- [ ] **Step 5:** Crear el proyecto CMake (generador `Visual Studio 17 2022`, preset `x64`, salida `pc/build`) con `smoke_test.cpp`: `CHECK(1 + 1 == 2);`. Crear el proyecto Android y su wrapper (`gradle wrapper --gradle-version 9.9.2`).
- [ ] **Step 6:** Ejecutar ambos comandos. Esperado: `100% tests passed` y `BUILD SUCCESSFUL`.
- [ ] **Step 7:** `git init`, rama `main`, commit `chore: project skeleton`.

---

### Task 2: Bus de fotogramas

**Files:** Create: `pc/common/framebus.h`, `framebus.cpp`, `pc/tests/framebus_test.cpp`.

**Interfaces:** Produces:

```cpp
struct Nv12View  { const uint8_t* y; const uint8_t* uv; uint32_t width, height, stride; };
struct Nv12Frame { uint32_t width = 0, height = 0; std::vector<uint8_t> data; Nv12View View() const; }; // stride == width
struct BusLimits { uint32_t maxWidth, maxHeight, maxFps; };
class FrameBusWriter {
 public:
  static std::optional<FrameBusWriter> Create(const std::wstring& path, BusLimits limits);
  bool Write(const Nv12View& frame, uint64_t nowMs);
};
class FrameBusReader {
 public:
  static std::optional<FrameBusReader> Open(const std::wstring& path);
  BusLimits Limits() const;
  bool ReadLatest(Nv12Frame& out, uint64_t nowMs, uint64_t staleAfterMs = 1000);
};
std::wstring DefaultBusPath(); // %ProgramData%\WebcamUsb\frames.bin
```

Archivo: cabecera con magia, versión y límites, más 3 ranuras de 3840×2160×3/2 bytes. Cada ranura usa un contador atómico (impar mientras se escribe). Archivo mapeado sin nombres `Global\`, porque el lector corre en otra sesión como LocalService. Crear con `FILE_ATTRIBUTE_TEMPORARY` y compartir lectura y escritura. El tiempo es `GetTickCount64()`.

- [ ] **Step 1: Pruebas** en `framebus_test.cpp`:
  - `missing_file`: `CHECK(!FrameBusReader::Open(path_inexistente));`
  - `roundtrip`: escribir 640×480 con Y=100, UV=50 en t=1000; leer en t=1500 → `true`, mismas dimensiones y bytes.
  - `stale`: leer en t=2001 → `false`.
  - `no_frame_yet`: recién creado → `false`.
  - `oversize`: escribir 4096×2160 → `Write` devuelve `false`.
  - `bad_header`: archivo de ceros o truncado → `Open` vacío.
  - `no_tearing`: un hilo escribe 2000 fotogramas, cada uno de un solo valor; el lector comprueba en cada lectura válida que todos los bytes Y son iguales.
- [ ] **Step 2:** Ejecutar. Esperado: falla al compilar.
- [ ] **Step 3:** Implementar. `Write` acepta `stride` mayor que `width`.
- [ ] **Step 4:** Ejecutar. Esperado: pasan.
- [ ] **Step 5:** Commit `feat: shared frame bus`.

---

### Task 3: Operaciones de imagen y cámara virtual (puerta de la etapa 1)

**Files:** Create: `pc/common/image.h`, `image.cpp`, `pc/tests/image_test.cpp`, `pc/vcam/*`, `pc/app/vcam_host.h`, `vcam_host.cpp`, `pc/app/main.cpp`, `installer/install.ps1`, `uninstall.ps1`, `docs/results-stage1.md`.

**Interfaces:** Consumes: Task 2. Produces:

```cpp
enum class Rotation { R0, R90, R180, R270 };
void Transform(const Nv12View& src, Rotation r, bool mirror, Nv12Frame& out); // rota (horario) y luego refleja
void FitInto(const Nv12View& src, uint32_t dstW, uint32_t dstH, Nv12Frame& out); // proporción conservada; bandas Y=16 UV=128
void RenderPlaceholder(uint32_t w, uint32_t h, Nv12Frame& out); // texto "SIN SEÑAL" con fuente de mapa de bits propia
class VirtualCameraHost { public: bool Start(); void Stop(); std::wstring LastError() const; };
```

La DLL parte de `VCamSampleSource` en un commit fijado (anotarlo en `pc/vcam/NOTICE`): conserva sus interfaces y atributos de activador, fuente y flujo; sustituye su generador por `FrameBusReader` + `FitInto`; quita Direct2D y cambia WIL por `winrt::com_ptr`. Entrega NV12 mediante el asignador de Windows con `IMF2DBuffer2`, al ritmo del formato negociado. Formatos, en orden: 1920×1080, 1280×720, 640×480; luego 2560×1440 y 3840×2160 si `Limits()` los permite; 30 fps, más 60 si `maxFps >= 60`. Sin archivo, usa 1920×1080 a 30. Reintenta abrirlo cada segundo.

- [ ] **Step 1: Pruebas** de imagen con un patrón 4×2 de valores Y `{1,2,3,4 / 5,6,7,8}`:
  - `R90` → 2×4, Y `{5,1,6,2,7,3,8,4}`.
  - `R180` → `{8,7,6,5,4,3,2,1}`.
  - `R0` con espejo → `{4,3,2,1,8,7,6,5}`.
  - `FitInto` de 1080×1920 en 1920×1080: píxel (0,0) Y=16; centro = valor de origen.
  - `FitInto` del mismo tamaño: bytes idénticos.
  - `RenderPlaceholder(640,480)`: `data.size() == 460800` y al menos dos valores Y distintos.
- [ ] **Step 2:** Ejecutar (falla), implementar `image.cpp`, ejecutar (pasa), commit `feat: nv12 operations`.
- [ ] **Step 3:** Implementar la DLL y `VirtualCameraHost` (enlazar `mfsensorgroup.lib`).
- [ ] **Step 4:** `webcam.exe --test-pattern` escribe barras en movimiento a 30 fps y enciende la cámara hasta cerrar.
- [ ] **Step 5:** `install.ps1` (administrador): detiene el servicio `FrameServer`; copia la DLL a `C:\Program Files\WebcamUsb\`; `regsvr32` (registro en HKLM); crea `%ProgramData%\WebcamUsb` con `icacls`: `*S-1-5-32-545` modificar, `*S-1-5-19` y `*S-1-15-2-1` leer. `uninstall.ps1` lo revierte. Una ruta dentro del perfil del usuario no sirve para la DLL.
- [ ] **Step 6:** Verificar con el usuario y anotar en `docs/results-stage1.md`: la cámara figura como "Webcam USB" y muestra las barras en la app Cámara, en Chrome y Edge (https://webcamtests.com) y en OmeTV. El video también llega al extremo receptor en https://webrtc.github.io/samples/src/content/peerconnection/pc1/ (el ejemplo VCamSample advierte que en algunas apps se ve la vista previa pero no se entrega). Al cerrar `webcam.exe` desaparece.
- [ ] **Step 7:** Commit `feat: virtual camera`.

**Puerta:** si Chrome u OmeTV no la muestran, detener el plan, informar al usuario y volver al diseño (filtro DirectShow o revisar las reglas del sitio).

---

### Task 4: Protocolo

**Files:** Create: `protocol/PROTOCOL.md`, `protocol/vectors/{hello_phone,start,controls}.hex`, `pc/common/protocol.{h,cpp}`, `pc/tests/protocol_test.cpp`, `android/.../Protocol.kt`, `android/.../ProtocolTest.kt`.

**Interfaces:** Todo en little-endian. Mensaje: `u32 longitudCarga, u8 tipo, carga`. `str` = `u8 n` + n bytes UTF-8.

| Tipo | Nombre | Sentido | Carga |
|---|---|---|---|
| 1 | HELLO | ambos | u16 versión=1, u8 rol (1 celular, 2 PC) |
| 2 | CAPS | → PC | u8 n; por cámara: str id, u8 lado (0 frontal, 1 trasera, 2 externa), f32 zoomMin, f32 zoomMax, i32 evMin, i32 evMax, f32 evPaso, u8 banderas (1 linterna, 2 fijar enfoque), u16 m; m × (u16 ancho, u16 alto, u8 fps) |
| 3 | START | → celular | str id, u16 ancho, u16 alto, u8 fps, u32 bps |
| 4 | STOP | → celular | vacía |
| 5 | CONTROLS | → celular | f32 zoom, i32 ev, u8 enfoque (0 auto, 1 fijo), u8 linterna |
| 6 | KEYFRAME | → celular | vacía |
| 7 | CONFIG | → PC | u16 ancho, u16 alto, u8 fps, SPS/PPS Annex B |
| 8 | FRAME | → PC | i64 ptsUs, u8 banderas (1 clave), datos Annex B |
| 9 | STATUS | → PC | u8 código (1 error de cámara, 2 error de codificador, 3 sin mediciones), str texto |

Máximo de carga: 8 388 608. Produces:

- C++: `enum class MsgType : uint8_t`, `struct Message{MsgType type; std::vector<uint8_t> payload;}`, `std::vector<uint8_t> Encode(const Message&)`, `class MessageReader{ bool Feed(std::span<const uint8_t>); std::optional<Message> Next(); }`; structs `Hello, Mode{width,height,fps}, CameraInfo, Caps{cameras}, StartRequest{cameraId,width,height,fps,bitrate}, Controls{zoom,ev,focusLocked,torch}, VideoConfig{width,height,fps,csd}, VideoFrame{ptsUs,key,data}, Status`, cada uno con `Message ToMessage(const T&)` y `std::optional<T> Parse<T>(const Message&)`.
- Kotlin: los mismos nombres como `data class`, con `toMessage()` y `companion fun parse(m: Message): T?`; `fun readMessage(input: InputStream): Message?`, `fun writeMessage(out: OutputStream, m: Message)`.

Vectores (mensaje completo):

```
hello_phone: 03 00 00 00 01 01 00 01
start:       0b 00 00 00 03 01 31 80 07 38 04 1e 00 24 f4 00     (cámara "1", 1920x1080, 30, 16000000)
controls:    0a 00 00 00 05 00 00 00 40 fe ff ff ff 01 00        (zoom 2.0, ev -2, fijo, sin linterna)
```

- [ ] **Step 1: Pruebas** en ambos lenguajes, leyendo los mismos `.hex`:
  - `vectors`: codificar los valores da exactamente esos bytes y decodificarlos devuelve los valores.
  - `byte_by_byte`: alimentar de a un byte produce un único mensaje al final.
  - `two_in_one`: dos mensajes juntos producen dos, en orden.
  - `oversize`: cabecera `01 00 80 00 08` (8 388 609) → `Feed` devuelve `false` / `readMessage` devuelve `null`, sin reservar la carga.
  - `truncated`: cada `Parse` de una carga recortada en un byte devuelve vacío (en FRAME y CONFIG, recortada dentro de los campos fijos); tipo desconocido se ignora.
- [ ] **Step 2:** Ejecutar ambos comandos (fallan).
- [ ] **Step 3:** Implementar y escribir `PROTOCOL.md` con la tabla.
- [ ] **Step 4:** Ejecutar (pasan). Commit `feat: usb protocol`.

---

### Task 5: Medición de la cámara (etapa 2)

**Files:** Create: `android/.../CameraProbe.kt`, `CapsStore.kt`, `CameraProbeTest.kt`; Modify: `MainActivity.kt`, `AndroidManifest.xml` (permiso `CAMERA`); Create: `docs/results-stage2.md`.

**Interfaces:** Consumes: `Caps`, `CameraInfo`, `Mode`. Produces:

```kotlin
val CANDIDATE_SIZES = listOf(640 to 480, 1280 to 720, 1920 to 1080, 2560 to 1440, 3840 to 2160); val CANDIDATE_FPS = listOf(30, 60)
fun filterCandidates(sizes: Set<Pair<Int,Int>>, minFrameNs: (Int,Int) -> Long, fpsUpper: Set<Int>, encoderOk: (Mode) -> Boolean): List<Mode>
fun passes(fps: Int, framesIn2s: Int): Boolean   // framesIn2s >= fps * 2 * 0.9
class CameraProbe(context: Context) { fun run(onProgress: (String) -> Unit): Caps }   // bloqueante, fuera del hilo principal
class CapsStore(dir: File) { fun save(c: Caps); fun load(): Caps? }                   // guarda el mensaje CAPS
```

- [ ] **Step 1: Pruebas:** `passes(30,54)` verdadero; `passes(30,53)` falso; `passes(60,108)` verdadero. `filterCandidates` con `minFrameNs` = 33 333 333 excluye 60 fps; excluye tamaños ausentes y los que `encoderOk` rechaza. `CapsStore`: guardar y cargar devuelve igual; archivo dañado → `null`.
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** `run` abre cada modo candidato contra la superficie de un codificador H.264 durante 2 s y conserva los que pasan; un fallo en un modo no detiene el resto. Botón "Medir cámara" que muestra la lista.
- [ ] **Step 4:** Con permiso del usuario: activar depuración USB, `adb install -r android\app\build\outputs\apk\debug\app-debug.apk`, medir y copiar la lista real a `docs/results-stage2.md`. Si `adb devices` no muestra el celular, proponer al usuario instalar el controlador USB de Motorola.
- [ ] **Step 5:** Commit `feat: camera probe`. Informar al usuario la calidad máxima disponible.

---

### Task 6: Transmisión desde el celular

**Files:** Create: `android/.../{VideoEncoder,CameraStreamer,OutgoingQueue,LinkServer,StreamService}.kt` y pruebas `OutgoingQueueTest.kt`, `ControlsTest.kt`, `LinkServerTest.kt`; Modify: `MainActivity.kt`, `AndroidManifest.xml`.

**Interfaces:** Consumes: Tasks 4 y 5. Produces:

```kotlin
class OutgoingQueue(maxPending: Int = 3) { fun push(f: VideoFrame): Boolean /* true = pedir fotograma clave */; fun poll(): VideoFrame?; fun clear(); val dropped: Long }
fun clampControls(c: Controls, info: CameraInfo): Controls
fun isAllowedPeer(uid: Int): Boolean   // solo 0 y 2000
class VideoEncoder(mode: Mode, bitrate: Int, onConfig: (ByteArray) -> Unit, onFrame: (VideoFrame) -> Unit) { val inputSurface: Surface; fun requestKeyframe(); fun stop() }
class CameraStreamer(context: Context) { fun start(cameraId: String, mode: Mode, target: Surface); fun apply(c: Controls); fun stop() }
```

- Codificador: AVC, entrada por superficie, CBR, fotograma clave cada 1 s, `KEY_MAX_B_FRAMES=0`, `KEY_LATENCY=1`, `KEY_PRIORITY=0`, `KEY_PREPEND_HEADER_TO_SYNC_FRAMES=1`, perfil High si existe.
- `LinkServer`: `LocalServerSocket("webcamusb")`, comprueba `peerCredentials.uid`, un cliente a la vez; envía HELLO y CAPS (o STATUS 3) y cierra si el HELLO de la PC trae otra versión. Al cortarse, detiene cámara y codificador y vuelve a escuchar.
- `StreamService`: primer plano, tipo `camera` (permisos `FOREGROUND_SERVICE`, `FOREGROUND_SERVICE_CAMERA`, `POST_NOTIFICATIONS`, `WAKE_LOCK`), bloqueo parcial de activación. La pantalla muestra conexión, calidad y botón "Iniciar / Detener".

- [ ] **Step 1: Pruebas:**
  - Cola: tres `delta` → `false`; el cuarto → `true`, cola vacía, `dropped == 4`; otro `delta` se descarta y devuelve `false`; un `key` se acepta y los siguientes también.
  - Cola llena y llega un `key`: se vacía, queda solo el `key` y devuelve `false`.
  - Controles: zoom 99 → `zoomMax`; ev −99 → `evMin`; linterna y enfoque fijo → `false` si la cámara no los admite.
  - `isAllowedPeer(2000)` y `(0)` verdadero; `(10123)` falso.
- [ ] **Step 2:** Ejecutar (falla), implementar la lógica, ejecutar (pasa).
- [ ] **Step 3:** Implementar codificador, cámara, servidor y servicio. START con un modo ausente de CAPS responde STATUS 1.
- [ ] **Step 4:** Verificar con la app iniciada y la pantalla apagada: `adb forward tcp:27183 localabstract:webcamusb`; un script de PowerShell que conecta, lee mensajes y envía START debe recibir HELLO, CAPS, CONFIG y al menos 100 FRAME en 5 s. Guardarlo en `scripts/probe-link.ps1`.
- [ ] **Step 5:** Commit `feat: phone streaming`.

---

### Task 7: Conexión en la PC

**Files:** Create: `pc/app/{adb,session}.{h,cpp}`, `pc/tests/{adb,session}_test.cpp`.

**Interfaces:** Consumes: Task 4. Produces:

```cpp
struct AdbDevice { std::string serial, state; };
std::vector<AdbDevice> ParseDevices(std::string_view adbDevicesOutput);
std::optional<AdbDevice> PickUsbDevice(const std::vector<AdbDevice>&); // excluye seriales con ':' o "._adb" y "emulator-"; prefiere state "device"
enum class LinkState { NoDevice, Unauthorized, AppNotRunning, VersionMismatch, Connected };
struct ITransport { virtual ~ITransport() = default; virtual int Read(std::span<uint8_t>, int timeoutMs) = 0; /* >0 bytes, 0 sin datos, -1 cerrado */ virtual bool Write(std::span<const uint8_t>) = 0; };
using TransportFactory = std::function<std::unique_ptr<ITransport>(LinkState& why)>;
TransportFactory MakeAdbTransportFactory(std::filesystem::path adbExe);
struct SessionEvents { std::function<void(LinkState)> onState; std::function<void(const Caps&)> onCaps; std::function<void(const VideoConfig&)> onConfig; std::function<void(VideoFrame)> onFrame; std::function<void(const Status&)> onStatus; };
class Session { public: Session(TransportFactory, SessionEvents, int retryMs = 1000); void Start(); void Stop();
  void SendStart(const StartRequest&); void SendControls(const Controls&); void RequestKeyframe(); };
```

La sesión envía su HELLO (rol 2) al conectar. La fábrica usa `adb -s <serial> forward tcp:0 localabstract:webcamusb`, conecta a `127.0.0.1` con `TCP_NODELAY` y la primera vez abre la app con `am start -n dev.webcamusb/.MainActivity`. Conexión cerrada o sin HELLO en 2 s = `AppNotRunning`. Sin datos durante 2 s tras START = reconectar. Al reconectar, repite el último START y CONTROLS.

- [ ] **Step 1: Pruebas:**
  - `ParseDevices` con encabezado, línea vacía, `device`, `unauthorized` y `offline`.
  - `PickUsbDevice`: lista con solo `192.168.1.5:5555`, `adb-XYZ._adb-tls-connect._tcp` y `emulator-5554` → vacío; con uno USB además → ese.
  - Sesión con transporte falso: HELLO v1 → `Connected`; HELLO v2 → `VersionMismatch` y no envía START.
  - `drop_mid_message`: media cabecera y luego −1 → sin `onFrame`, nuevo intento, y tras HELLO reenvía el último START.
  - `silence`: sin datos tras START → reconecta en menos de 2,5 s.
  - `bad_length`: cierra el transporte y reintenta.
  - `stop`: `Stop()` regresa en menos de 1 s aun sin dispositivo.
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** Commit `feat: pc link`.

---

### Task 8: Decodificación y video de punta a punta (puerta de la etapa 3)

**Files:** Create: `pc/app/{decoder,frame_queue,pipeline}.{h,cpp}`, pruebas correspondientes; Modify: `main.cpp`; Create: `docs/results-stage3.md`.

**Interfaces:** Consumes: Tasks 2, 3, 4, 7. Produces:

```cpp
class FrameQueue { public: explicit FrameQueue(size_t maxPending = 3); bool Push(VideoFrame); std::optional<VideoFrame> Pop(); void Clear(); uint64_t Dropped() const; }; // misma regla que OutgoingQueue
class H264Decoder { public: static std::unique_ptr<H264Decoder> Create(); bool Configure(const VideoConfig&); bool Decode(const VideoFrame&, std::vector<Nv12Frame>& out); };
struct Stats { double fps, mbps; uint64_t dropped; };
class Pipeline { public: Pipeline(FrameBusWriter&, std::function<void()> requestKeyframe); ~Pipeline();
  void OnConfig(const VideoConfig&); void OnFrame(VideoFrame); void SetTransform(Rotation, bool mirror); Stats TakeStats(); void SetPreview(std::function<void(const Nv12Frame&)>); };
```

Decodificador: `CLSID_CMSH264DecoderMFT` con `CODECAPI_AVLowLatencyMode` y D3D11 si está disponible; recorta con `MF_MT_MINIMUM_DISPLAY_APERTURE` y respeta el paso de fila; atiende `MF_E_TRANSFORM_STREAM_CHANGE`.

- [ ] **Step 1: Pruebas:** las dos reglas de cola de la Task 6. Para el decodificador, un ayudante de prueba codifica con el codificador H.264 de Media Foundation 10 fotogramas lisos (Y=120):
  - `720p`: salen al menos 9 de 1280×720, Y central 120 ± 4.
  - `1080p_crop`: salida exactamente 1920×1080, última fila 120 ± 4.
  - `reconfigure`: de 720p a 1080p en el mismo objeto.
  - `garbage`: bytes aleatorios no cierran el programa y un fotograma clave posterior se decodifica.
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** `Pipeline` decodifica en un hilo propio, transforma y escribe en el bus; ante un error de decodificación vacía la cola y pide fotograma clave. `webcam.exe --stream` usa la frontal a 1080p30.
- [ ] **Step 4:** Verificar con el usuario y anotar: video real en Chrome y OmeTV; al desenchufar aparece "SIN SEÑAL" y al enchufar vuelve solo.
- [ ] **Step 5:** Commit `feat: end to end video`.

---

### Task 9: Ventana, controles y ajustes

**Files:** Create: `pc/app/{settings,window}.{h,cpp}`, `pc/tests/settings_test.cpp`; Modify: `main.cpp`.

**Interfaces:** Consumes: Tasks 3, 7, 8. Produces:

```cpp
struct Settings { std::string cameraId; uint16_t width = 1920, height = 1080; uint8_t fps = 30; uint32_t bitrate = 16000000; Rotation rotation = Rotation::R0; bool mirror = false; BusLimits limits{1920,1080,30}; };
Settings LoadSettings(const std::filesystem::path&); void SaveSettings(const std::filesystem::path&, const Settings&);  // %LOCALAPPDATA%\WebcamUsb\settings.ini
uint32_t DefaultBitrate(uint16_t w, uint16_t h, uint8_t fps);
std::optional<StartRequest> ChooseStart(const Settings&, const Caps&);
```

Tasas: hasta 720p 8 Mbps; 1080p30 16; 1080p60 24; 1440p 28; 4K 40; control de 4 a 60.

`ChooseStart`: cámara guardada, o la frontal, o la primera; modo guardado, o el mayor que no supere lo guardado, o el menor disponible; sin modos, vacío.

Ventana Win32: vista previa (640×360, hasta 30 fps), listas de cámara, resolución y fps, calidad, rotar, espejo, zoom, exposición, enfoque fijo, linterna (desactivados si no se admiten), estado en español para cada `LinkState` y para STATUS, y fps, Mbps y descartados. Si las capacidades superan `limits`, guarda los nuevos y avisa: "Reinicia el programa para ofrecer más calidad en la cámara". Una sola instancia a la vez.

- [ ] **Step 1: Pruebas:** archivo ausente o con basura → valores iniciales; guardar y cargar devuelve igual; `DefaultBitrate(1920,1080,30) == 16000000` y `(3840,2160,30) == 40000000`; `ChooseStart` en cada rama descrita (guardado 4K con máximo 1080p → 1080p).
- [ ] **Step 2:** Ejecutar (falla), implementar, ejecutar (pasa).
- [ ] **Step 3:** Implementar la ventana. Verificar cada control en el equipo, y que rotar y espejo se vean en el navegador.
- [ ] **Step 4:** Commit `feat: control window`.

---

### Task 10: Instalador y aceptación

**Files:** Create: `installer/package.ps1`, `README.md`, `docs/results-final.md`; Modify: `install.ps1`, `uninstall.ps1`.

**Interfaces:** Consumes: todo lo anterior. Produces: carpeta `dist\WebcamUsb\` con `webcam.exe`, la DLL, `adb.exe` y sus DLL, el APK e `install.ps1`.

- [ ] **Step 1:** `package.ps1` compila en Release y arma `dist\`. `install.ps1` copia todo a `C:\Program Files\WebcamUsb\`, crea un acceso directo en el menú Inicio e instala el APK si hay un celular autorizado. `README.md`: depuración USB, instalación, uso y desinstalación.
- [ ] **Step 2:** Desinstalar todo y reinstalar desde `dist\`. Esperado: basta conectar, abrir ambos programas y tocar "Iniciar".
- [ ] **Step 3:** Aceptación, anotada en `docs/results-final.md`:
  - Chrome, Edge y OmeTV muestran el video.
  - 30 minutos a 1080p30 sin cortes; anotar descartados y temperatura percibida.
  - Cada modo superior medido en `results-stage2.md`, 5 minutos cada uno.
  - Retraso: apuntar el celular a un cronómetro en pantalla y fotografiar juntos cronómetro y vista del navegador, 5 veces; promedio menor de 150 ms.
  - Retraso igual al minuto 1 y al minuto 30.
  - Desconectar y reconectar 5 veces.
- [ ] **Step 4:** Informar cada objetivo que no se cumpla con su valor medido. Commit `feat: installer and acceptance results`.
