// Que muestra la pantalla en cada situacion. No depende de Android.
package dev.webcamusb

enum class Action { MEASURE, START, STOP, NONE }

data class Screen(
    val title: String,
    val live: Boolean,
    val button: String,
    val action: Action,
    val detail: String,
    val showRemeasure: Boolean,
)

private val STREAMING = Regex("Transmitiendo (\\d+)x(\\d+) a (\\d+) fps")

/** state es el texto del servicio de transmision. */
fun screenFor(running: Boolean, measuring: Boolean, measured: Boolean, state: String): Screen {
    if (measuring) {
        return Screen(
            "Midiendo…", false, "Midiendo…", Action.NONE,
            "Deja el teléfono quieto, con luz y sin salir de la app.", false,
        )
    }
    if (running) {
        val mode = STREAMING.matchEntire(state)
        return when {
            mode != null -> {
                val (_, height, fps) = mode.destructured
                Screen(
                    "Transmitiendo", true, "Detener", Action.STOP, "${height}p · $fps fps", false,
                )
            }
            state == "Esperando a la PC" || state == "PC conectada" ->
                Screen(state, false, "Detener", Action.STOP, "", false)
            state == "Detenido" -> Screen("Iniciando…", false, "Detener", Action.STOP, "", false)
            else -> Screen("Atención", false, "Detener", Action.STOP, state, false)
        }
    }
    // Detenido: si habia un error, se explica debajo.
    val detail = if (state == "Detenido") "" else state
    return if (measured) {
        Screen("Detenido", false, "Iniciar", Action.START, detail, true)
    } else {
        Screen("Detenido", false, "Medir cámara", Action.MEASURE, detail, false)
    }
}
