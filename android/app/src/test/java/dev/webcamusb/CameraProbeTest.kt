package dev.webcamusb

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class CameraProbeTest {

    @get:Rule
    val folder = TemporaryFolder()

    private val allSizes = CANDIDATE_SIZES.toSet()
    private val bothRates = setOf(30, 60)

    @Test
    fun passesNeedsNinetyPercentOfTheFrames() {
        assertTrue(passes(30, 54))
        assertFalse(passes(30, 53))
        assertTrue(passes(60, 108))
        assertFalse(passes(60, 107))
    }

    @Test
    fun slowSensorExcludes60() {
        val modes = filterCandidates(allSizes, { _, _ -> 33_333_333L }, bothRates) { true }
        assertEquals(CANDIDATE_SIZES.map { Mode(it.first, it.second, 30) }, modes)
    }

    @Test
    fun fastSensorKeepsBothRates() {
        val modes = filterCandidates(allSizes, { _, _ -> 16_666_666L }, bothRates) { true }
        assertEquals(10, modes.size)
        assertEquals(Mode(640, 480, 30), modes[0])
        assertEquals(Mode(640, 480, 60), modes[1])
    }

    @Test
    fun excludesAbsentSizesRatesAndEncoderRejections() {
        val sizes = setOf(1280 to 720, 1920 to 1080, 800 to 600)
        val modes = filterCandidates(sizes, { _, _ -> 10_000_000L }, bothRates) {
            !(it.width == 1920 && it.fps == 60)
        }
        assertEquals(listOf(Mode(1280, 720, 30), Mode(1280, 720, 60), Mode(1920, 1080, 30)), modes)

        val only30 = filterCandidates(sizes, { _, _ -> 10_000_000L }, setOf(15, 30)) { true }
        assertEquals(listOf(30, 30), only30.map { it.fps })
    }

    @Test
    fun picksTheSteadiestFpsRange() {
        assertEquals(30 to 30, pickFpsRange(listOf(15 to 30, 30 to 30, 24 to 30), 30))
        assertEquals(24 to 30, pickFpsRange(listOf(15 to 30, 24 to 30, 60 to 60), 30))
        assertNull(pickFpsRange(listOf(15 to 30), 60))
    }

    private val caps = Caps(
        listOf(
            CameraInfo(
                "1", 0, 1f, 4f, -6, 6, 0.5f, torch = false, focusLock = false,
                modes = listOf(Mode(1920, 1080, 30)),
            ),
        ),
    )

    @Test
    fun storeRoundTrip() {
        val store = CapsStore(folder.root)
        assertNull(store.load())
        store.save(caps)
        assertEquals(caps, store.load())
        assertEquals(caps, CapsStore(folder.root).load())
        val newer = Caps(emptyList())
        store.save(newer)
        assertEquals(newer, store.load())
    }

    @Test
    fun damagedStoreLoadsNothing() {
        val store = CapsStore(folder.root)
        store.save(caps)
        val file = folder.root.listFiles()!!.single()
        val good = file.readBytes()

        file.writeBytes(good.copyOf(good.size - 3))
        assertNull(store.load())
        file.writeBytes(byteArrayOf(1, 2, 3))
        assertNull(store.load())
        file.writeBytes(ByteArray(0))
        assertNull(store.load())
        file.writeBytes(Status(1, "x").toMessage().let { message ->
            java.io.ByteArrayOutputStream().also { writeMessage(it, message) }.toByteArray()
        })
        assertNull(store.load())
        assertNull(CapsStore(File(folder.root, "missing")).load())
    }
}
