package dev.webcamusb

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Test
import java.io.PipedInputStream
import java.io.PipedOutputStream
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

class LinkSessionTest {

    private class FakeSource(private val failure: String? = null) : VideoSource {
        val calls = LinkedBlockingQueue<Any>()

        @Volatile
        var listener: VideoListener? = null

        override fun start(request: StartRequest, listener: VideoListener) {
            calls.put(request)
            failure?.let { throw IllegalStateException(it) }
            this.listener = listener
        }

        override fun apply(controls: Controls) = calls.put(controls)
        override fun requestKeyframe() = calls.put("keyframe")
        override fun stop() = calls.put("stop")

        /** Siguiente llamada que no sea un stop preventivo. */
        fun next(): Any? {
            while (true) {
                val call = calls.poll(2, TimeUnit.SECONDS)
                if (call != "stop") return call
            }
        }

        fun awaitStop(): Boolean {
            while (true) {
                val call = calls.poll(2, TimeUnit.SECONDS) ?: return false
                if (call == "stop") return true
            }
        }
    }

    private val caps = Caps(
        listOf(
            CameraInfo(
                "1", 0, 1f, 4f, -6, 6, 0.5f, torch = false, focusLock = false,
                modes = listOf(Mode(1920, 1080, 30)),
            ),
        ),
    )
    private val request = StartRequest("1", 1920, 1080, 30, 16_000_000)

    private val toPhone = PipedOutputStream()
    private val phoneInput = PipedInputStream(toPhone, 1 shl 16)
    private val phoneOutput = PipedOutputStream()
    private val fromPhone = PipedInputStream(phoneOutput, 1 shl 16)
    private var session: Thread? = null

    private fun start(source: VideoSource, measured: Caps? = caps) {
        val link = LinkSession(phoneInput, phoneOutput, measured, source) {
            toPhone.close()
            phoneOutput.close()
        }
        session = thread { link.run() }
    }

    private fun send(message: Message) {
        writeMessage(toPhone, message)
        toPhone.flush()
    }

    private fun receive(): Message = readMessage(fromPhone)!!

    private fun greet() {
        send(Hello(1, 2).toMessage())
        assertEquals(Hello(1, 1), Hello.parse(receive()))
        assertEquals(caps, Caps.parse(receive()))
    }

    private fun ended(): Boolean {
        session!!.join(2000)
        return !session!!.isAlive
    }

    @After
    fun tearDown() {
        toPhone.close()
        session?.join(2000)
    }

    @Test(timeout = 5000)
    fun greetsWithHelloAndCaps() {
        start(FakeSource())
        greet()
    }

    @Test(timeout = 5000)
    fun withoutMeasurementsReportsStatus3() {
        start(FakeSource(), null)
        send(Hello(1, 2).toMessage())
        assertEquals(MsgType.HELLO, receive().type)
        assertEquals(3, Status.parse(receive())!!.code)
    }

    @Test(timeout = 5000)
    fun anotherProtocolVersionCloses() {
        val source = FakeSource()
        start(source)
        send(Hello(2, 2).toMessage())
        send(request.toMessage())
        assertEquals(true, ended())
        assertFalse(source.calls.any { it is StartRequest })
    }

    @Test(timeout = 5000)
    fun anythingBeforeHelloCloses() {
        val source = FakeSource()
        start(source)
        send(request.toMessage())
        assertEquals(true, ended())
        assertFalse(source.calls.any { it is StartRequest })
    }

    @Test(timeout = 5000)
    fun unmeasuredModeIsRejected() {
        val source = FakeSource()
        start(source)
        greet()
        send(request.copy(width = 3840, height = 2160).toMessage())
        assertEquals(1, Status.parse(receive())!!.code)
        send(request.copy(cameraId = "9").toMessage())
        assertEquals(1, Status.parse(receive())!!.code)
        assertFalse(source.calls.any { it is StartRequest })
    }

    @Test(timeout = 5000)
    fun startSendsConfigAndThenFrames() {
        val source = FakeSource()
        start(source)
        greet()
        send(request.toMessage())
        assertEquals(request, source.next())
        assertEquals(Controls(1f, 0, false, false), source.next())

        val config = VideoConfig(1920, 1080, 30, byteArrayOf(0, 0, 0, 1, 0x67))
        val first = VideoFrame(1, true, byteArrayOf(5))
        val second = VideoFrame(2, false, byteArrayOf(6))
        source.listener!!.onConfig(config)
        source.listener!!.onFrame(first)
        source.listener!!.onFrame(second)
        assertEquals(config, VideoConfig.parse(receive()))
        assertEquals(first, VideoFrame.parse(receive()))
        assertEquals(second, VideoFrame.parse(receive()))
    }

    @Test(timeout = 5000)
    fun forwardsControlsClampedKeyframeAndStop() {
        val source = FakeSource()
        start(source)
        greet()
        send(request.toMessage())
        source.next()
        source.next()
        send(Controls(99f, 99, true, true).toMessage())
        assertEquals(Controls(4f, 6, false, false), source.next())
        send(Message(MsgType.KEYFRAME))
        assertEquals("keyframe", source.next())
        source.calls.clear()
        send(Message(MsgType.STOP))
        assertEquals(true, source.awaitStop())
    }

    @Test(timeout = 5000)
    fun controlsSentBeforeStartAreAppliedOnStart() {
        val source = FakeSource()
        start(source)
        greet()
        send(Controls(3f, 2, false, false).toMessage())
        send(request.toMessage())
        assertEquals(request, source.next())
        assertEquals(Controls(3f, 2, false, false), source.next())
    }

    @Test(timeout = 5000)
    fun cameraFailureIsReportedAndTheLinkSurvives() {
        val source = FakeSource(failure = "ocupada")
        start(source)
        greet()
        send(request.toMessage())
        val status = Status.parse(receive())!!
        assertEquals(1, status.code)
        assertEquals(true, status.text.contains("ocupada"))
        send(request.toMessage())
        assertEquals(1, Status.parse(receive())!!.code)
    }

    @Test(timeout = 5000)
    fun disconnectStopsTheCamera() {
        val source = FakeSource()
        start(source)
        greet()
        send(request.toMessage())
        source.next()
        source.next()
        source.calls.clear()
        toPhone.close()
        assertEquals(true, source.awaitStop())
        assertEquals(true, ended())
        assertNull(readMessage(fromPhone))
    }
}
