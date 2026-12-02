# EasyCam

Usa un celular Android como webcam de Windows 11, solo por cable USB, sin OBS. La cámara
aparece en el navegador como **EasyCam**.

## Requisitos

- Windows 11 de 64 bits.
- Android 12 o posterior. Solo se ha probado en un Moto G60s con LineageOS (Android 16);
  en otros celulares puede comportarse distinto.
- Un cable USB que transmita datos.

## Preparar el celular (una sola vez)

1. En *Ajustes > Información del teléfono*, toca 7 veces *Número de compilación*.
2. En *Opciones para desarrolladores*, activa **Depuración USB**.

## Descargar e instalar

No hace falta compilar nada. Se necesita Internet al instalar por primera vez.

1. En el celular, activa la depuración USB (arriba), conéctalo y acepta *¿Permitir
   depuración por USB?* si aparece.
2. En la PC, descarga `EasyCam-Setup-x.y.z.exe` desde la
   [última versión](https://github.com/Joako4859/EasyCam/releases/latest) y ábrelo.
3. El programa no está firmado: si aparece *Windows protegió su PC*, pulsa *Más
   información > Ejecutar de todas formas*. Con *Control inteligente de aplicaciones*
   activado, Windows puede bloquearlo sin ofrecer esa opción.
4. Acepta el permiso de administrador.
5. El instalador descarga de Google `adb`, la herramienta que comunica la PC con el
   celular. Lee las condiciones del SDK de Android y, si las aceptas, marca la casilla. Antes
   de instalarla comprueba que esté firmada por Google.
6. Pulsa *Instalar*. La pantalla final dice si la app quedó instalada en el celular. Si no,
   acepta el aviso en el celular y vuelve a ejecutar el instalador, o instala ahí
   `EasyCam-x.y.z.apk`, que se descarga de la misma página.
7. Abre **EasyCam** en el celular, toca **Medir cámara** una vez y espera a que termine.

Si tenías la versión anterior (*Webcam USB*), el instalador la quita y conserva tus
ajustes. En el navegador tendrás que elegir la cámara **EasyCam**.

## Uso diario

1. Conecta el cable.
2. En el celular, abre **EasyCam** y toca **Iniciar**. Puedes apagar la pantalla.
3. En la PC, abre **EasyCam** desde el menú Inicio.
4. En el navegador, elige la cámara **EasyCam**.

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
| Abre EasyCam en el celular y toca Iniciar | Eso mismo |
| El navegador muestra *SIN SEÑAL* | El programa está abierto pero no llega video |
| La cámara no aparece | Reinicia el navegador; si sigue, vuelve a instalar |

No incluye audio: usa el micrófono de la PC.

## Desinstalar

Cierra el programa y entra en *Configuración > Aplicaciones > Aplicaciones instaladas >
EasyCam > Desinstalar*.

La app del celular se quita como cualquier otra. Los ajustes quedan en
`%LOCALAPPDATA%\WebcamUsb`.

## Compilar

Necesita Visual Studio Build Tools 2022, JDK 17, el SDK de Android, Gradle e Inno Setup 6.7
en las rutas de `scripts\env.ps1`, `scripts/test.sh` e `installer\package.ps1`; ajústalas a
tu equipo.

- `sh scripts/test.sh all` compila y prueba.
- `scripts\test-get-adb.ps1`, `scripts\test-phone-app.ps1` y `scripts\test-installer.ps1`
  prueban la descarga de `adb`, la instalación de la app del celular y el instalador sin
  tocar la instalación real.
- `installer\package.ps1 -Version 1.1.0` deja las descargas en `dist\`.

## Créditos

La cámara virtual parte de [VCamSample](https://github.com/smourier/VCamSample), de Simon
Mourier (licencia MIT, ver `pc\vcam\NOTICE`). `adb` es de las platform-tools de Android.
