package dev.webcamusb

import org.junit.Assert.assertEquals
import org.junit.Test

class ConfigEmitterTest {

    private val sent = mutableListOf<List<Byte>>()
    private val emitter = ConfigEmitter { sent.add(it.toList()) }
    private val sps = byteArrayOf(0, 0, 0, 1, 0x67, 0, 0, 0, 1, 0x68)

    // Moto G60s: el formato de salida llega sin csd y los SPS/PPS vienen en un bufer aparte.
    @Test
    fun takesTheConfigBufferWhenTheFormatHasNone() {
        emitter.offer(ByteArray(0))
        emitter.offer(sps)
        emitter.beforeFrame()
        assertEquals(listOf(sps.toList()), sent)
    }

    @Test
    fun theSameConfigTwiceIsSentOnce() {
        emitter.offer(sps)
        emitter.offer(sps.copyOf())
        emitter.beforeFrame()
        assertEquals(listOf(sps.toList()), sent)
    }

    // La PC necesita CONFIG antes del primer fotograma aunque no haya SPS/PPS aparte.
    @Test
    fun framesAreAlwaysPrecededByAConfig() {
        emitter.offer(ByteArray(0))
        emitter.beforeFrame()
        emitter.beforeFrame()
        assertEquals(listOf(emptyList<Byte>()), sent)
    }

    @Test
    fun aNewConfigIsSentAgain() {
        val other = byteArrayOf(0, 0, 0, 1, 0x67, 1)
        emitter.offer(sps)
        emitter.beforeFrame()
        emitter.offer(other)
        assertEquals(listOf(sps.toList(), other.toList()), sent)
    }
}
