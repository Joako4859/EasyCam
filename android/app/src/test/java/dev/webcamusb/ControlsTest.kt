package dev.webcamusb

import org.junit.Assert.assertEquals
import org.junit.Test

class ControlsTest {

    private fun info(torch: Boolean, focusLock: Boolean) =
        CameraInfo("0", 1, 1f, 8f, -12, 12, 0.5f, torch, focusLock, emptyList())

    @Test
    fun clampsToTheCameraRanges() {
        val clamped = clampControls(Controls(99f, -99, true, true), info(true, true))
        assertEquals(Controls(8f, -12, true, true), clamped)
        assertEquals(
            Controls(1f, 12, false, false),
            clampControls(Controls(0.1f, 99, false, false), info(true, true)),
        )
    }

    @Test
    fun disablesWhatTheCameraLacks() {
        val clamped = clampControls(Controls(2f, 1, true, true), info(false, false))
        assertEquals(Controls(2f, 1, false, false), clamped)
    }

    @Test
    fun zoomThatIsNotANumberBecomesTheMinimum() {
        val clamped = clampControls(Controls(Float.NaN, 0, false, false), info(false, false))
        assertEquals(1f, clamped.zoom)
    }
}
