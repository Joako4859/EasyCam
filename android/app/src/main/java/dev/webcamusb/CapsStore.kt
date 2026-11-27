package dev.webcamusb

import java.io.File
import java.io.IOException

/** Guarda en disco el mensaje CAPS con el resultado de la medicion. */
class CapsStore(private val dir: File) {
    private val file = File(dir, "caps.bin")

    fun save(c: Caps) {
        dir.mkdirs()
        val temporary = File(dir, "caps.tmp")
        temporary.outputStream().use { writeMessage(it, c.toMessage()) }
        if (!temporary.renameTo(file)) {
            file.delete()
            if (!temporary.renameTo(file)) throw IOException("No se pudo guardar la medicion")
        }
    }

    fun load(): Caps? = try {
        file.inputStream().use { input -> readMessage(input)?.let(Caps::parse) }
    } catch (_: IOException) {
        null
    }
}
