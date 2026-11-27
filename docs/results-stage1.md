# Etapa 1: cámara virtual con imagen de prueba

Fecha: 2026-11-27 · Resultado: **superada**

Comprobado por el usuario con `webcam-usb.exe --test-pattern` (barras en movimiento):

| Dónde | Resultado |
|---|---|
| OmeTV, vista previa | Se ven las barras |
| Prueba de llamada WebRTC, extremo receptor | Se ven las barras |
| webcamtests.com (navegador Chrome/Edge) | Se ven las barras |
| App Cámara de Windows | Sin comprobar |
| La cámara desaparece al cerrar el programa | Sin comprobar |

Incidencia resuelta: el instalador no arrancaba porque Sony Imaging Edge Webcam ejecuta un
proceso `Webcam.exe`. El programa pasó a llamarse `webcam-usb.exe`.
