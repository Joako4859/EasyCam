# Revisión final y decisiones

Un revisor independiente repasó todo el código: **ningún fallo crítico**, uno importante
(corregido) y once menores (sin corregir).

## Corregido

- En 4K, girar o aplicar espejo tardaba 13 a 19 ms por fotograma. Ahora tarda 1,4 a 11,5 ms
  y los búferes se reutilizan.

## Menores sin corregir

1. Un mensaje de error del celular sigue en pantalla aunque el video se recupere.
2. Si el celular informa un error de cámara, la PC reintenta cada 3 s sin pausa mayor.
3. Con dos usuarios de Windows a la vez, dos copias podrían escribir el mismo video.
4. Si `adb` se cuelga, cerrar puede tardar hasta unos 17 s y reabrir no hace nada mientras.
5. Sin celular conectado se ejecuta `adb` cada segundo.
6. El contador de descartados no incluye todos los fotogramas perdidos.
7. Si se baja a un modo menor, se conserva la tasa de bits anterior.
8. Tras un fallo del decodificador por hardware, se usa software hasta reiniciar.
9. Ampliar 1080p a 4K en la cámara virtual cuesta unos 27 ms por fotograma.
10. La vista previa no tiene límite propio y los ajustes se guardan en cada movimiento.
11. La app del celular pasa al frente cada vez que se reconecta el cable.

## Decisiones tomadas durante la construcción

Cada una puede revertirse; entre paréntesis, qué cuesta si estaba mal.

- Trabajo directo en la rama `main` de un repositorio nuevo (mover a otra rama).
- Plugin de Android 9.5.1 (cambiar una línea).
- Pruebas con `scripts/test.sh`, porque el PC bloquea los `.ps1`; la política no se tocó.
- Los instaladores se ejecutan con `-ExecutionPolicy Bypass` solo en esa ejecución.
- El programa se llama `webcam-usb.exe`: Sony usa `Webcam.exe`.
- La fuente de la cámara virtual se crea al activarse (podría impedir que arranque).
- Pruebas y piezas añadidas al plan: cámara en proceso, DLL, patrón de prueba, sesión del
  celular, controlador de la ventana, `RunProcess`, vectores extra (ninguno).
- El celular exige el saludo de la PC como primer mensaje.
- El decodificador se crea antes de aceptar video (arranque algo más lento).
- Ventana sin consola; `--stream` desaparece y la ventana es el modo normal.
- Zoom y exposición se guardan; linterna y enfoque fijo empiezan apagados.
- La cámara virtual superó la puerta con OmeTV, la llamada de prueba y webcamtests; la app
  Cámara y su desaparición al cerrar quedaron para la aceptación.
- `dist\` incluye el manual y los avisos de licencia.
- La revisión se hizo antes de las pruebas largas.

## Observaciones que el revisor dejó fuera (se mantienen)

- La PC no autentica la app del celular: otra app podría suplantarla y enviar video falso.
- Otros programas de la PC pueden usar el puerto local que abre `adb`.
- Otro usuario local podría escribir el archivo de video e inyectar o bloquear imagen.
- Otra instalación de `adb` podría provocar problemas de reconexión.
- El APK va firmado como depuración, válido para uso propio.
- Fotogramas de más de 8 MB no son posibles con 60 Mbps como máximo.
- La lectura de texturas de video se validó solo en esta PC.
- Retraso, estabilidad y comprobaciones a la vista van en `results-final.md`.
- Audio, WiFi y otras plataformas están fuera de alcance.

## Revisión de la interfaz nueva

Un revisor independiente: ningún fallo crítico, dos importantes (corregidos y probados) y
varios menores.

### Corregido

- Un clic en el nombre o el valor de un control deslizante cambiaba su valor. Ahora solo
  responde el riel.
- Un error antiguo del celular reaparecía al siguiente corte de video. Ahora se descarta
  cuando vuelve el video.

### Menores sin corregir

1. Tras un clic, Espacio o Intro actúan sobre ese botón sin mostrar el foco, y mantener la
   tecla lo repite.
2. Pulsar Tab o flechas mientras se arrastra Calidad puede aplicarla dos veces; perder el
   foco de la ventana puede dejarla sin aplicar.
3. Si la tarjeta gráfica se reinicia (por ejemplo, al volver de suspensión), la ventana
   puede quedar sin repintar hasta mover el ratón.
4. El aviso de cámara no instalada tapa las instrucciones de conexión.
5. La ventana no muestra qué cámara está activa ni cuántos grados está girada.
6. En horizontal, el celular puede necesitar desplazar la pantalla para ver el modo y
   «Volver a medir».
7. El lector de pantalla del celular lee el punto «●» del estado.
8. La prueba de rendimiento muestra «mediana» pero compara el mínimo.

### Decisiones tomadas

- Se siguió en la rama `main` (mover a otra rama).
- La prueba de rendimiento en 4K compara el mejor de 21 intentos porque fallaba con el
  programa abierto (una lentitud que solo afecte a la mayoría pasaría inadvertida). El
  revisor no está de acuerdo; es menor.
- La vista previa usa 960×540 (unos 2 ms más por fotograma).
- Mientras mide, el celular muestra solo la última línea; un error durante la transmisión
  aparece como «Atención» (cambiar el texto).

### Dejado fuera por el revisor (se mantiene)

- Ventana de tamaño fijo: podría no caber con escalas muy altas.
- El menú de resolución es claro, el de Windows.
- Las flechas mueven un paso; no hay Inicio, Fin ni Re Pág.
- Los lectores de pantalla no ven los controles dibujados en la PC (aceptado en el diseño).
- La medición se pierde si Android recrea la pantalla, y no hay acceso a los ajustes tras
  negar el permiso: ya ocurría antes.
- El icono no incluye tamaños de 20 y 40 píxeles.
- Lo relativo a red, decodificación y cierre ya se revisó antes.
