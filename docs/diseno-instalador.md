# Diseño: instalador .exe y nombre EasyCam

Fecha: 2026-11-30 · Estado: **aprobado** · Tamaño: cambio mediano

## Qué se quiere

Instalar el programa de PC con un `.exe`, de forma más intuitiva, que se descargue con el
nombre EasyCam. El usuario eligió usar **EasyCam en todo** lo visible.

Hoy hay que descomprimir un ZIP, desbloquearlo, abrir PowerShell como administrador y
escribir un comando.

## No se busca

Firmar el programa, publicar en tiendas, actualizar solo ni cambiar cómo funciona la cámara.

## Formas de hacerlo

| Opción | A favor | En contra |
|---|---|---|
| **Inno Setup** (propuesta) | Asistente conocido, en español, desinstala desde Configuración | Herramienta de terceros para compilar |
| Instalador propio en C++ | Todo propio | Mucho más trabajo y más errores posibles con permisos y desinstalación |
| MSI con WiX | Formato de Windows | Más complejo y sin ventaja para este caso |

Se usa Inno Setup: solo arma el instalador, no forma parte de la cámara.

## Nombre

| Cambia a EasyCam | No cambia (interno) |
|---|---|
| Programa `EasyCam.exe` y carpeta `C:\Program Files\EasyCam` | Identificador de la app `dev.webcamusb` |
| Menú Inicio, ventana, cabecera y mensajes | CLSID de la cámara, socket y mutex |
| Cámara que ve el navegador | `%LOCALAPPDATA%\WebcamUsb` (ajustes) |
| Nombre y notificación de la app del celular | `%ProgramData%\WebcamUsb` (video compartido) |
| Manual y textos del instalador | Nombre de la carpeta del proyecto y `vcam.dll` |

Versión 1.1.0 (en Android, `versionCode` 2). Al no cambiar lo interno, los ajustes se
conservan y la app del celular se actualiza encima de la anterior.

## Asistente

Archivo: `EasyCam-Setup-1.1.0.exe`. En español, pide permiso de administrador.

1. **Bienvenida.**
2. **adb de Google** (solo si falta): enlace a las condiciones del SDK de Android y casilla
   «Acepto». Sin marcarla no se puede seguir.
3. **Instalar**, con acceso directo en el escritorio opcional. La carpeta no se elige: los
   servicios de cámara de Windows deben poder leerla.
4. **Final:** casilla «Abrir EasyCam» (se abre sin permisos de administrador).

Al instalar, en este orden:

1. Si falta `adb`, se descarga con `get-adb.ps1`, que ya comprueba la firma de Google. Si
   falla, se avisa y no se cambia nada.
2. Si está la versión anterior (`C:\Program Files\WebcamUsb`), se quita.
3. Se copian los archivos, se registra la cámara y se prepara la carpeta de video. Tras la
   revisión se endurecieron sus permisos: el instalador crea `frames.bin` y los usuarios
   solo pueden leerlo y escribirlo, sin crear ni borrar nada en la carpeta, para que nadie
   la convierta en un enlace hacia archivos del sistema.
4. Si hay un celular conectado y autorizado, se instala la app, esperando como máximo dos
   minutos. Si no se puede, un aviso explica cómo instalarla con el APK o volviendo a
   ejecutar el instalador.

Con el programa abierto, el instalador pide cerrarlo.

## Desinstalar

Desde *Configuración > Aplicaciones > EasyCam*. Quita programa, cámara, `adb` y accesos
directos. Conserva los ajustes y la app del celular.

## Qué se publica

`EasyCam-Setup-1.1.0.exe` y `EasyCam-1.1.0.apk`. El instalador sustituye al ZIP y a
`install.ps1`/`uninstall.ps1`, que se eliminan para mantener una sola forma de instalar.

## Límites conocidos

- Sin firma, SmartScreen mostrará «Windows protegió su PC» (*Más información > Ejecutar de
  todas formas*). Con *Control inteligente de aplicaciones* activado, Windows puede
  bloquearlo sin esa opción.
- Algún antivirus puede desconfiar de un instalador sin firma que descarga archivos.

## Necesario para compilar

Inno Setup 6.7.3 (`innosetup-6.7.3.exe`, 10,6 MB, de
`github.com/jrsoftware/issrc/releases`), instalado en `E:\dev-tools\innosetup` tras
comprobar su SHA-256. Es gratuito; su autor pide comprar una licencia para uso comercial.

## Pruebas

- Automáticas: nombres visibles, archivos que empaqueta el instalador, detección del
  programa abierto y descargador de `adb`.
- En la PC, con el usuario: actualizar desde la versión actual, instalar, elegir la cámara
  EasyCam en el navegador y desinstalar.

## A cargo de quien lo construya

Organización del script de Inno Setup, redacción exacta de los textos y comandos de
compilación.
