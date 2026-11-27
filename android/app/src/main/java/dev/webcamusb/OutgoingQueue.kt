package dev.webcamusb

/**
 * Fotogramas pendientes de envio. Si el envio se atrasa se descarta todo y se espera un
 * fotograma clave, para que el retraso no se acumule.
 */
class OutgoingQueue(private val maxPending: Int = 3) {
    private val pending = ArrayDeque<VideoFrame>()
    private var waitingForKey = false

    @get:Synchronized
    var dropped: Long = 0
        private set

    /** true: hay que pedir un fotograma clave al codificador. */
    @Synchronized
    fun push(f: VideoFrame): Boolean {
        if (f.key) {
            if (pending.size >= maxPending) {
                dropped += pending.size
                pending.clear()
            }
            waitingForKey = false
        } else if (waitingForKey) {
            dropped++
            return false
        } else if (pending.size >= maxPending) {
            dropped += pending.size + 1
            pending.clear()
            waitingForKey = true
            return true
        }
        pending.addLast(f)
        return false
    }

    @Synchronized
    fun poll(): VideoFrame? = pending.removeFirstOrNull()

    @Synchronized
    fun clear() {
        pending.clear()
        waitingForKey = false
    }
}
