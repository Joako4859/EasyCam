# Diseño: logo e interfaz minimalista

Fecha: 2026-11-27 · Estado: **aprobado sobre el dibujo** · Tamaño: cambio mediano

## Qué se quiere

Un logo propio y una interfaz «más simple y minimalista», en la PC y en el celular, sin
perder funciones. El usuario eligió el logo de la lente con base (opción A) y aprobó el
dibujo. Las medidas y colores son provisionales; no hay un sistema de diseño previo.

## Logo

Cuadrado redondeado violeta; encima, un aro blanco con un punto central y una base en forma
de T. Se usa en el programa, el menú Inicio, la ventana y la app del celular.

## Colores

| Uso | Valor |
|---|---|
| Fondo | `#0F1115` |
| Superficie | `#181B22` |
| Líneas y rieles | `#2A2F3A` |
| Texto | `#E8EAF0` |
| Texto secundario | `#A0A8BA` |
| Acento (botones activos) | `#6F4EF2` |
| Conectado / transmitiendo | `#4ADEA8` |

El estado siempre lleva texto además del color.

## PC

- Cabecera: logo, «Webcam USB» y estado («Conectado» o «Sin conexión»).
- La vista previa ocupa casi toda la ventana.
- Cuatro botones redondos: **Cámara** (cambia de cámara), **Girar** (90° cada vez),
  **Espejo** y **Ajustes**.
- **Ajustes** abre un panel a la derecha: resolución, fotogramas, zoom, luz (exposición),
  calidad, enfoque fijo, linterna y los datos de fps, Mbps y descartados. Lo que la cámara
  no admite aparece atenuado.
- Las instrucciones y los errores aparecen sobre la imagen. Un error del celular se quita
  cuando vuelve el video.
- El aviso de reiniciar aparece como una franja.
- Se maneja también con teclado: Tab para moverse, Espacio o Intro para pulsar y flechas en
  los controles deslizantes.

## Celular

- Estado arriba, un botón redondo grande, el modo («1080p · 30 fps») y «Volver a medir».
- El botón dice «Medir cámara» la primera vez; después «Iniciar» o «Detener».

## Enfoques

| Enfoque | A favor | En contra |
|---|---|---|
| **Dibujar la interfaz con Direct2D (elegido por Claude)** | Un solo programa, sin descargas | Los lectores de pantalla no ven los controles dibujados |
| Interfaz web con WebView2 | Estilos más fáciles | Hay que descargar su kit y llevar la vista previa a la web |
| Rehacer el programa en otro marco | Controles modernos ya hechos | Mucho trabajo y herramientas nuevas |

## Fuera de alcance

Funciones nuevas, tema claro, ventana redimensionable y animaciones.
