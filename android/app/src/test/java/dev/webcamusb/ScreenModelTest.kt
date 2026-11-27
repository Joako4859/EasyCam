package dev.webcamusb

import org.junit.Assert.assertEquals
import org.junit.Test

class ScreenModelTest {

    @Test
    fun firstTimeAsksToMeasure() {
        assertEquals(
            Screen("Detenido", false, "Medir cámara", Action.MEASURE, "", false),
            screenFor(running = false, measuring = false, measured = false, state = "Detenido"),
        )
    }

    @Test
    fun measuredAndStoppedOffersToStart() {
        assertEquals(
            Screen("Detenido", false, "Iniciar", Action.START, "", true),
            screenFor(false, false, true, "Detenido"),
        )
    }

    @Test
    fun streamingShowsTheMode() {
        assertEquals(
            Screen("Transmitiendo", true, "Detener", Action.STOP, "1080p · 30 fps", false),
            screenFor(true, false, true, "Transmitiendo 1920x1080 a 30 fps"),
        )
        assertEquals(
            "2160p · 30 fps",
            screenFor(true, false, true, "Transmitiendo 3840x2160 a 30 fps").detail,
        )
    }

    @Test
    fun waitingForThePcIsNotLive() {
        assertEquals(
            Screen("Esperando a la PC", false, "Detener", Action.STOP, "", false),
            screenFor(true, false, true, "Esperando a la PC"),
        )
        assertEquals("PC conectada", screenFor(true, false, true, "PC conectada").title)
    }

    @Test
    fun cameraErrorsWhileRunningGoToTheDetail() {
        val screen = screenFor(true, false, true, "Otra aplicación tomó la cámara")
        assertEquals("Atención", screen.title)
        assertEquals("Otra aplicación tomó la cámara", screen.detail)
        assertEquals(Action.STOP, screen.action)
    }

    @Test
    fun measuringBlocksTheButton() {
        assertEquals(
            Screen("Midiendo…", false, "Midiendo…", Action.NONE,
                "Deja el teléfono quieto, con luz y sin salir de la app.", false),
            screenFor(false, true, false, "Detenido"),
        )
    }

    @Test
    fun startFailureIsExplained() {
        val screen = screenFor(false, false, true, "No se pudo iniciar: x")
        assertEquals("Detenido", screen.title)
        assertEquals("No se pudo iniciar: x", screen.detail)
        assertEquals(Action.START, screen.action)
    }
}
