// Protocolo entre la app del celular y el programa de la PC. Ver protocol/PROTOCOL.md.
package dev.webcamusb

import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

const val PROTOCOL_VERSION = 1
const val MAX_PAYLOAD = 8 * 1024 * 1024

enum class MsgType(val code: Int) {
    HELLO(1), CAPS(2), START(3), STOP(4), CONTROLS(5), KEYFRAME(6), CONFIG(7), FRAME(8), STATUS(9);

    companion object {
        fun of(code: Int): MsgType? = entries.firstOrNull { it.code == code }
    }
}

class Message(val type: MsgType, val payload: ByteArray = ByteArray(0)) {
    override fun equals(other: Any?) =
        other is Message && type == other.type && payload.contentEquals(other.payload)

    override fun hashCode() = 31 * type.hashCode() + payload.contentHashCode()
}

private fun InputStream.readExactly(count: Int): ByteArray? {
    val bytes = ByteArray(count)
    var done = 0
    while (done < count) {
        val read = read(bytes, done, count - done)
        if (read < 0) return null
        done += read
    }
    return bytes
}

/**
 * Siguiente mensaje conocido, o null si la conexion termino o llego algo imposible.
 * Los errores de E/S se propagan.
 */
fun readMessage(input: InputStream): Message? {
    while (true) {
        val header = input.readExactly(5) ?: return null
        val length = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN).getInt(0)
        // Una longitud negativa es un u32 mayor que el maximo.
        if (length < 0 || length > MAX_PAYLOAD) return null
        val payload = input.readExactly(length) ?: return null
        val type = MsgType.of(header[4].toInt() and 0xFF) ?: continue
        return Message(type, payload)
    }
}

fun writeMessage(out: OutputStream, m: Message) {
    val header = ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.payload.size).put(m.type.code.toByte())
    out.write(header.array())
    out.write(m.payload)
}

private class Writer(size: Int) {
    private val buffer = ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN)

    fun u8(v: Int) = apply { buffer.put(v.toByte()) }
    fun u16(v: Int) = apply { buffer.putShort(v.toShort()) }
    fun i32(v: Int) = apply { buffer.putInt(v) }
    fun i64(v: Long) = apply { buffer.putLong(v) }
    fun f32(v: Float) = apply { buffer.putFloat(v) }
    fun bytes(v: ByteArray) = apply { buffer.put(v) }
    fun message(type: MsgType) = Message(type, buffer.array().copyOf(buffer.position()))
}

/** Texto en UTF-8 de 255 bytes como maximo, sin partir un caracter. */
private fun textBytes(text: String): ByteArray {
    val bytes = text.toByteArray(Charsets.UTF_8)
    if (bytes.size <= 255) return bytes
    var length = 255
    while (length > 0 && (bytes[length].toInt() and 0xC0) == 0x80) length--
    return bytes.copyOf(length)
}

private fun Writer.text(bytes: ByteArray) = u8(bytes.size).bytes(bytes)

private class Reader(message: Message) {
    private val buffer = ByteBuffer.wrap(message.payload).order(ByteOrder.LITTLE_ENDIAN)

    fun u8() = buffer.get().toInt() and 0xFF
    fun u16() = buffer.short.toInt() and 0xFFFF
    fun i32() = buffer.int
    fun i64() = buffer.long
    fun f32() = buffer.float
    fun bytes(count: Int) = ByteArray(count).also { buffer.get(it) }
    fun text() = String(bytes(u8()), Charsets.UTF_8)
    fun rest() = bytes(buffer.remaining())
    val finished get() = !buffer.hasRemaining()
}

/** null si el tipo no corresponde o la carga esta incompleta o sobra. */
private fun <T> parseAs(m: Message, type: MsgType, body: Reader.() -> T): T? {
    if (m.type != type) return null
    val reader = Reader(m)
    return try {
        reader.body().takeIf { reader.finished }
    } catch (_: java.nio.BufferUnderflowException) {
        null
    }
}

/** role: 1 celular, 2 PC. */
data class Hello(val version: Int = PROTOCOL_VERSION, val role: Int) {
    fun toMessage() = Writer(3).u16(version).u8(role).message(MsgType.HELLO)

    companion object {
        fun parse(m: Message) = parseAs(m, MsgType.HELLO) { Hello(u16(), u8()) }
    }
}

data class Mode(val width: Int, val height: Int, val fps: Int)

/** facing: 0 frontal, 1 trasera, 2 externa. */
data class CameraInfo(
    val id: String,
    val facing: Int,
    val zoomMin: Float,
    val zoomMax: Float,
    val evMin: Int,
    val evMax: Int,
    val evStep: Float,
    val torch: Boolean,
    val focusLock: Boolean,
    val modes: List<Mode>,
)

data class Caps(val cameras: List<CameraInfo>) {
    fun toMessage(): Message {
        val ids = cameras.map { textBytes(it.id) }
        val size = 1 + cameras.indices.sumOf { 25 + ids[it].size + cameras[it].modes.size * 5 }
        val w = Writer(size).u8(cameras.size)
        cameras.forEachIndexed { i, c ->
            w.text(ids[i]).u8(c.facing).f32(c.zoomMin).f32(c.zoomMax)
                .i32(c.evMin).i32(c.evMax).f32(c.evStep)
                .u8((if (c.torch) 1 else 0) or (if (c.focusLock) 2 else 0))
                .u16(c.modes.size)
            c.modes.forEach { w.u16(it.width).u16(it.height).u8(it.fps) }
        }
        return w.message(MsgType.CAPS)
    }

    companion object {
        fun parse(m: Message) = parseAs(m, MsgType.CAPS) {
            Caps(
                List(u8()) {
                    val id = text()
                    val facing = u8()
                    val zoomMin = f32()
                    val zoomMax = f32()
                    val evMin = i32()
                    val evMax = i32()
                    val evStep = f32()
                    val flags = u8()
                    val modes = List(u16()) { Mode(u16(), u16(), u8()) }
                    CameraInfo(
                        id, facing, zoomMin, zoomMax, evMin, evMax, evStep,
                        flags and 1 != 0, flags and 2 != 0, modes,
                    )
                },
            )
        }
    }
}

data class StartRequest(
    val cameraId: String,
    val width: Int,
    val height: Int,
    val fps: Int,
    val bitrate: Int,
) {
    fun toMessage(): Message {
        val id = textBytes(cameraId)
        return Writer(10 + id.size).text(id).u16(width).u16(height).u8(fps).i32(bitrate)
            .message(MsgType.START)
    }

    companion object {
        fun parse(m: Message) =
            parseAs(m, MsgType.START) { StartRequest(text(), u16(), u16(), u8(), i32()) }
    }
}

data class Controls(val zoom: Float, val ev: Int, val focusLocked: Boolean, val torch: Boolean) {
    fun toMessage() = Writer(10).f32(zoom).i32(ev)
        .u8(if (focusLocked) 1 else 0).u8(if (torch) 1 else 0)
        .message(MsgType.CONTROLS)

    companion object {
        fun parse(m: Message) =
            parseAs(m, MsgType.CONTROLS) { Controls(f32(), i32(), u8() != 0, u8() != 0) }
    }
}

/** csd: SPS/PPS en Annex B. */
class VideoConfig(val width: Int, val height: Int, val fps: Int, val csd: ByteArray) {
    fun toMessage() =
        Writer(5 + csd.size).u16(width).u16(height).u8(fps).bytes(csd).message(MsgType.CONFIG)

    override fun equals(other: Any?) = other is VideoConfig && width == other.width &&
        height == other.height && fps == other.fps && csd.contentEquals(other.csd)

    override fun hashCode() = 31 * (31 * (31 * width + height) + fps) + csd.contentHashCode()

    companion object {
        fun parse(m: Message) =
            parseAs(m, MsgType.CONFIG) { VideoConfig(u16(), u16(), u8(), rest()) }
    }
}

class VideoFrame(val ptsUs: Long, val key: Boolean, val data: ByteArray) {
    fun toMessage() =
        Writer(9 + data.size).i64(ptsUs).u8(if (key) 1 else 0).bytes(data).message(MsgType.FRAME)

    override fun equals(other: Any?) = other is VideoFrame && ptsUs == other.ptsUs &&
        key == other.key && data.contentEquals(other.data)

    override fun hashCode() = 31 * (31 * ptsUs.hashCode() + key.hashCode()) + data.contentHashCode()

    companion object {
        fun parse(m: Message) =
            parseAs(m, MsgType.FRAME) { VideoFrame(i64(), u8() and 1 != 0, rest()) }
    }
}

/** code: 1 error de camara, 2 error de codificador, 3 sin mediciones. */
data class Status(val code: Int, val text: String) {
    fun toMessage(): Message {
        val bytes = textBytes(text)
        return Writer(2 + bytes.size).u8(code).text(bytes).message(MsgType.STATUS)
    }

    companion object {
        fun parse(m: Message) = parseAs(m, MsgType.STATUS) { Status(u8(), text()) }
    }
}
