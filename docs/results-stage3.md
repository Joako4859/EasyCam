# Etapa 3: video de punta a punta

Fecha: 2026-11-27 · Resultado: **superada**

`webcam-usb.exe --stream`, cámara frontal a 1920×1080 y 30 fps.

| Comprobación | Resultado |
|---|---|
| Video real en el navegador (usuario) | Funciona |
| Fluidez tras la corrección (usuario) | «Fluido, todo bien» |
| Desconectar y reconectar el cable | Sin informe detallado; se repite en la aceptación final |
| La cámara desaparece al cerrar | Sin informe detallado; se repite en la aceptación final |

## Incidencia: tirones

- Síntoma: unos 15 fps en el navegador y fotogramas descartados creciendo.
- Medido: la cámara producía 30,0 fps; a la cámara virtual llegaban 14,7.
- Causa: ahorro de energía de Windows para el programa en segundo plano; la decodificación
  pasaba de unos 9 ms a 62 ms por fotograma.
- Corrección: el programa renuncia a ese ahorro (`performance_test` lo reproduce).

## Observación

El Moto G60s envía CONFIG sin SPS/PPS: van dentro de cada fotograma clave y la PC los usa
desde ahí.
