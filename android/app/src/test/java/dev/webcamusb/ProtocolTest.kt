package dev.webcamusb

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream

class ProtocolTest {

    private fun vector(name: String): ByteArray =
        File(System.getProperty("wcu.vectors"), "$name.hex").readText().trim()
            .split(Regex("\\s+")).map { it.toInt(16).toByte() }.toByteArray()

    private fun encode(message: Message): ByteArray =
        ByteArrayOutputStream().also { writeMessage(it, message) }.toByteArray()

    private fun decode(bytes: ByteArray): Message =
        readMessage(ByteArrayInputStream(bytes))!!

    private val hello = Hello(1, 1)
    private val start = StartRequest("1", 1920, 1080, 30, 16_000_000)
    private val controls = Controls(2.0f, -2, focusLocked = true, torch = false)
    private val caps = Caps(
        listOf(
            CameraInfo(
                "0", 0, 1.0f, 8.0f, -12, 12, 0.5f, torch = false, focusLock = true,
                modes = listOf(Mode(1920, 1080, 30), Mode(1280, 720, 60)),
            ),
        ),
    )
    private val config = VideoConfig(1280, 720, 30, byteArrayOf(0, 0, 0, 1, 0x67))
    private val frame = VideoFrame(1_000_000, true, byteArrayOf(0, 0, 0, 1, 0x65))
    private val status = Status(3, "sin")

    private fun <T> check(name: String, value: T, message: Message, parse: (Message) -> T?) {
        val expected = vector(name)
        assertArrayEquals(name, expected, encode(message))
        assertEquals(name, value, parse(decode(expected)))
    }

    @Test
    fun vectors() {
        check("hello_phone", hello, hello.toMessage(), Hello::parse)
        check("start", start, start.toMessage(), StartRequest::parse)
        check("controls", controls, controls.toMessage(), Controls::parse)
        check("caps", caps, caps.toMessage(), Caps::parse)
        check("config", config, config.toMessage(), VideoConfig::parse)
        check("frame", frame, frame.toMessage(), VideoFrame::parse)
        check("status", status, status.toMessage(), Status::parse)
        assertArrayEquals(byteArrayOf(0, 0, 0, 0, 4), encode(Message(MsgType.STOP)))
        assertArrayEquals(byteArrayOf(0, 0, 0, 0, 6), encode(Message(MsgType.KEYFRAME)))
    }

    @Test
    fun byteByByte() {
        val bytes = vector("start")
        val trickle = object : InputStream() {
            private var next = 0
            override fun read(): Int = if (next < bytes.size) bytes[next++].toInt() and 0xFF else -1
            override fun read(b: ByteArray, off: Int, len: Int): Int {
                val value = read()
                if (value < 0) return -1
                b[off] = value.toByte()
                return 1
            }
        }
        assertEquals(start, StartRequest.parse(readMessage(trickle)!!))
        assertNull(readMessage(trickle))
    }

    @Test
    fun twoInOne() {
        val stream = ByteArrayInputStream(vector("hello_phone") + vector("controls"))
        assertEquals(MsgType.HELLO, readMessage(stream)!!.type)
        assertEquals(MsgType.CONTROLS, readMessage(stream)!!.type)
        assertNull(readMessage(stream))
    }

    @Test
    fun oversize() {
        assertNull(readMessage(ByteArrayInputStream(byteArrayOf(0x01, 0x00, 0x80.toByte(), 0x00, 0x08))))
        assertNull(readMessage(ByteArrayInputStream(byteArrayOf(-1, -1, -1, -1, 8))))
    }

    @Test
    fun cutStream() {
        val bytes = vector("start")
        for (keep in 0 until bytes.size) {
            assertNull(readMessage(ByteArrayInputStream(bytes.copyOf(keep))))
        }
    }

    private fun <T> truncated(message: Message, below: Int, parse: (Message) -> T?) {
        for (keep in 0 until below) {
            assertNull("$keep", parse(Message(message.type, message.payload.copyOf(keep))))
        }
    }

    @Test
    fun truncatedPayloads() {
        truncated(hello.toMessage(), hello.toMessage().payload.size, Hello::parse)
        truncated(start.toMessage(), start.toMessage().payload.size, StartRequest::parse)
        truncated(controls.toMessage(), controls.toMessage().payload.size, Controls::parse)
        truncated(caps.toMessage(), caps.toMessage().payload.size, Caps::parse)
        truncated(status.toMessage(), status.toMessage().payload.size, Status::parse)
        truncated(config.toMessage(), 5, VideoConfig::parse)
        truncated(frame.toMessage(), 9, VideoFrame::parse)
        assertNull(StartRequest.parse(hello.toMessage()))
    }

    @Test
    fun unknownTypeIsIgnored() {
        val stream = ByteArrayInputStream(byteArrayOf(2, 0, 0, 0, 200.toByte(), 1, 2) + vector("hello_phone"))
        assertEquals(MsgType.HELLO, readMessage(stream)!!.type)
    }

    @Test
    fun longTextFitsInOneByteLength() {
        assertEquals(255, Status.parse(Status(1, "a".repeat(300)).toMessage())!!.text.length)
        assertEquals("a".repeat(254), Status.parse(Status(1, "a".repeat(254) + "ñ").toMessage())!!.text)
    }
}
