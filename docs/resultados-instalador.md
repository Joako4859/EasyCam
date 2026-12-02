# Instalador EasyCam 1.1.0: resultados

Fecha: 2026-12-01 · Estado: **probado automáticamente e instalado en la PC; faltan reinstalar con el navegador usando la cámara y desinstalar**

Archivos: `dist\EasyCam-Setup-1.1.0.exe` y `dist\EasyCam-1.1.0.apk`.

## Comprobado

| Prueba | Resultado |
|---|---|
| Pruebas del programa de PC (17) y de la app Android | Pasan |
| Descarga de `adb` y comprobación de la firma, con archivos locales | Pasan |
| App del celular con un `adb` falso: instala, sin permiso, falla, no responde | Pasan |
| Instalador de prueba: sin aceptar, sin descarga, programa abierto, instalar quitando la versión anterior, reinstalar, desinstalar | Pasan |
| Carpeta de video: un enlace puesto antes no toca otra carpeta; el video se puede escribir; no se pueden crear ni borrar archivos | Pasa |
| El instalador normal compila | Sí |

`performance_test` falló a ratos mientras la cámara y otros programas estaban abiertos; el
código que mide no cambió y pasó al repetirlo.

## Instalación real en la PC (2026-12-01)

La versión de prueba del instalador no pide administrador, así que esas partes se
comprobaron instalando de verdad desde el asistente, con *Webcam USB* instalado y el celular
conectado:

| Comprobación | Resultado |
|---|---|
| Descarga real de `adb` desde Google | Los tres archivos con firma válida de Google |
| Versión anterior (*Webcam USB*) | Quitada; la carpeta ya no existe |
| Cámara registrada con la DLL de `C:\Program Files\EasyCam` | Sí |
| Menú Inicio y entrada en Aplicaciones instaladas | Sí (EasyCam 1.1.0) |
| Carpeta de video | Dueño Administradores; el programa extendió `frames.bin` a 37 MB |
| App en el celular | Instalada, versión 1.1.0 |
| Programa abierto desde el instalador | Sin permisos de administrador |
| Cámara EasyCam en el navegador con imagen | Sí, según el usuario |

## Pendiente de probar

- Ejecutar el instalador con el programa abierto: debe pedir cerrarlo.
- Reinstalar con el navegador usando la cámara.
- Desinstalar desde Configuración y volver a instalar.
- El acceso directo del escritorio (opcional) y los avisos de Windows con otro usuario.

## Revisión independiente

Sin fallos críticos. Se corrigieron los dos importantes: los permisos de la carpeta de video
y la espera sin límite al instalar la app del celular.

Quedan pendientes estos detalles menores:

- Si Windows pide reiniciar, la nota del celular puede tapar las opciones de reinicio.
- Con un archivo bloqueado y otra cuenta de administrador, la cámara se registra cuando un
  administrador inicia sesión.
- Si se cancela después de quitar la versión anterior, hay que volver a ejecutar el
  instalador.
- Los mensajes del paso del celular son imprecisos con dos celulares, un emulador u otra
  cuenta de administrador.
- Cualquier fallo al preparar `adb` se titula como problema de Internet.
- Los servicios de cámara se detienen incluso en una instalación limpia.
- La descarga no se puede cancelar ni muestra avance, y si se interrumpe a la fuerza deja
  restos.
- Al actualizar desde *Webcam USB* se vuelve a descargar `adb`.
- Tres detalles de robustez interna: comillas en la ruta de destino, un error poco probable
  sin capturar y la carga de módulos de PowerShell del usuario.
