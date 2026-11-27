# Aceptación final

Estado: **incompleta**. Equipo: PC con Windows 11 y Moto G60s (LineageOS, Android 16).

## Medido hasta ahora (2026-11-27, automático, manejando la ventana)

| Comprobación | Resultado |
|---|---|
| 4K a 30 fps, 20 s | 30,04 fps, 0 descartes nuevos |
| 4K con espejo, 20 s | 30,00 fps, 0 descartes nuevos |
| 4K girado 90°, 20 s | 30,00 fps, 0 descartes nuevos |
| Cambio de cámara, resolución y calidad | El celular responde a cada cambio |
| Zoom, exposición y enfoque fijo | El celular aplica el valor pedido |
| Transmisión con la pantalla apagada (etapa de pruebas del celular) | Correcta a 1080p y 4K |

## Pendiente

| Objetivo | Estado |
|---|---|
| Desinstalar y reinstalar desde `dist\` | Pendiente |
| Chrome, Edge y OmeTV muestran el video | Pendiente con la versión instalada |
| Espejo, giro y linterna comprobados a la vista | Pendiente |
| 30 minutos a 1080p30 sin cortes | Pendiente |
| Cada modo superior, 5 minutos | Pendiente |
| Retraso menor de 150 ms (5 fotos) | Pendiente |
| Mismo retraso al minuto 1 y al 30 | Pendiente |
| Desconectar y reconectar 5 veces | Pendiente |
| La cámara desaparece al cerrar el programa | Pendiente |

## Observaciones del usuario (2026-11-27)

- Con la versión instalada, «anda bien».
- Tras reiniciar el celular, la ROM genérica de LineageOS no conserva la configuración y la
  depuración USB puede quedar apagada. El usuario lo atribuye al celular; al reactivarla, el
  programa reconecta solo.

## Interfaz nueva, comprobada con el celular (versión compilada, antes de reinstalar)

Cambio de cámara, girar, espejo, zoom, luz, calidad (un solo reinicio por arrastre), enfoque
fijo, menú de resolución, Esc y Tab. Los clics en nombres y valores no cambian nada. La
linterna no se probó.
