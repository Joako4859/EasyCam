# Protocolo celular ↔ PC (versión 1)

Todo en little-endian. Cada mensaje es `u32 longitudCarga, u8 tipo, carga`.
`str` es `u8 n` seguido de n bytes UTF-8. La carga máxima es 8 388 608 bytes; una longitud
mayor obliga a cerrar la conexión. Un tipo desconocido se ignora.

Al conectar, cada lado envía HELLO.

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

Los archivos de `vectors/` son mensajes completos en hexadecimal; las pruebas de C++ y de
Kotlin los leen para asegurar que ambos lados coinciden.
