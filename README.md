# Webcam USB

Usa un celular Android como webcam de Windows 11, solo por cable USB, sin OBS. La cámara
aparece en el navegador como **Webcam USB**.

## Requisitos

- Windows 11 de 64 bits.
- Android 12 o posterior. Solo se ha probado en un Moto G60s con LineageOS (Android 16);
  en otros celulares puede comportarse distinto.
- Un cable USB que transmita datos.

## Preparar el celular (una sola vez)

1. En *Ajustes > Información del teléfono*, toca 7 veces *Número de compilación*.
2. En *Opciones para desarrolladores*, activa **Depuración USB**.

## Descargar e instalar

No hace falta compilar nada.

La app del celular también se publica suelta (`EasyCam-x.y.z.apk`): puedes descargarla en el
celular e instalarla desde ahí. La PC sigue necesitando el ZIP.

1. Descarga `EasyCam-x.y.z.zip` desde la
   [última versión](https://github.com/Joako4859/EasyCam/releases/latest).
2. Haz clic derecho en el ZIP, entra en *Propiedades* y, si aparece, marca
   **Desbloquear**. Después descomprímelo.
3. Conecta el celular.
4. Abre PowerShell **como administrador**, entra en la carpeta con `cd` y ejecuta:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\install.ps1
   ```

5. El instalador necesita `adb`, la herramienta de Google que comunica la PC con el celular.
   Te mostrará el enlace a las condiciones del SDK de Android; si las aceptas, escribe
   `ACEPTO`. La descargará de Google y comprobará que esté firmada por Google.
6. Acepta en el celular *¿Permitir depuración por USB?*, marcando *Permitir siempre*. Si el
   instalador avisa que no pudo instalar la app, vuelve a ejecutarlo.
7. Abre la app **Webcam USB** en el celular, toca **Medir cámara** una vez y espera a que
   termine.

Sin Internet, puedes copiar tú `adb.exe`, `AdbWinApi.dll` y `AdbWinUsbApi.dll` de las
[Platform-Tools](https://developer.android.com/tools/releases/platform-tools) en la carpeta
antes de ejecutar el instalador.

`-ExecutionPolicy Bypass` permite ese script solo en esa ejecución; no cambia la
configuración de Windows. Con el celular conectado, instala también la app. El programa no
está firmado, así que Windows puede mostrar advertencias.

## Uso diario

1. Conecta el cable.
2. En el celular, abre **Webcam USB** y toca **Iniciar**. Puedes apagar la pantalla.
3. En la PC, abre **Webcam USB** desde el menú Inicio.
4. En el navegador, elige la cámara **Webcam USB**.

La cámara existe solo mientras el programa de la PC está abierto. Pon el celular en
horizontal; si la imagen sale girada, usa **Girar**.

La primera vez que el programa conoce tu celular puede pedir que lo reinicies para ofrecer
resoluciones superiores a 1080p. El navegador y cada sitio deciden la calidad que envían a
la otra persona; normalmente la reducen.

### Botones del programa

| Botón | Qué hace |
|---|---|
| Cámara | Cambia entre la frontal y la trasera |
| Girar | Gira la imagen 90° cada vez |
| Espejo | Invierte la imagen de lado a lado |
| Ajustes | Abre el panel: resolución, fotogramas, zoom, luz, calidad, enfoque fijo y linterna |

Los controles atenuados son los que esa cámara no admite. Con el teclado: **Tab** para
moverte, **Espacio** o **Intro** para pulsar, flechas para los controles deslizantes y
**Esc** para cerrar los ajustes.

## Si algo falla

| Mensaje o síntoma | Qué hacer |
|---|---|
| Conecta el celular por USB… | Revisa el cable y la depuración USB |
| Autoriza esta PC… | Acepta el aviso en el celular |
| Abre Webcam USB en el celular y toca Iniciar | Eso mismo |
| El navegador muestra *SIN SEÑAL* | El programa está abierto pero no llega video |
| La cámara no aparece | Reinicia el navegador; si sigue, vuelve a instalar |

No incluye audio: usa el micrófono de la PC.

## Desinstalar

Cierra el programa y, en PowerShell como administrador:

```powershell
powershell -ExecutionPolicy Bypass -File "C:\Program Files\WebcamUsb\uninstall.ps1"
```

La app del celular se quita como cualquier otra. Los ajustes quedan en
`%LOCALAPPDATA%\WebcamUsb`.

## Compilar

Necesita Visual Studio Build Tools 2022, JDK 17, el SDK de Android y Gradle en las rutas de
`scripts\env.ps1` y `scripts/test.sh`; ajústalas a tu equipo. `sh scripts/test.sh all`
compila y prueba; `installer\package.ps1` arma `dist\WebcamUsb` y
`installer\release.ps1 -Version 1.0.0` crea el ZIP de descarga.

## Créditos

La cámara virtual parte de [VCamSample](https://github.com/smourier/VCamSample), de Simon
Mourier (licencia MIT, ver `pc\vcam\NOTICE`). `adb` es de las platform-tools de Android.
