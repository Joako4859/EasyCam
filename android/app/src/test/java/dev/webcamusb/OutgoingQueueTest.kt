package dev.webcamusb

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class OutgoingQueueTest {

    private fun delta(pts: Long) = VideoFrame(pts, false, byteArrayOf(1))
    private fun key(pts: Long) = VideoFrame(pts, true, byteArrayOf(2))

    private fun OutgoingQueue.drain() = generateSequence { poll() }.map { it.ptsUs }.toList()

    @Test
    fun keepsOrder() {
        val queue = OutgoingQueue()
        assertFalse(queue.push(key(1)))
        assertFalse(queue.push(delta(2)))
        assertEquals(listOf(1L, 2L), queue.drain())
        assertNull(queue.poll())
        assertEquals(0L, queue.dropped)
    }

    @Test
    fun overflowDropsEverythingAndAsksForAKeyframeOnce() {
        val queue = OutgoingQueue()
        for (i in 1L..3L) assertFalse(queue.push(delta(i)))
        assertTrue(queue.push(delta(4)))
        assertNull(queue.poll())
        assertEquals(4L, queue.dropped)

        assertFalse(queue.push(delta(5)))
        assertNull(queue.poll())
        assertEquals(5L, queue.dropped)

        assertFalse(queue.push(key(6)))
        assertFalse(queue.push(delta(7)))
        assertEquals(listOf(6L, 7L), queue.drain())
    }

    @Test
    fun keyframeReplacesAFullQueue() {
        val queue = OutgoingQueue()
        for (i in 1L..3L) queue.push(delta(i))
        assertFalse(queue.push(key(4)))
        assertEquals(listOf(4L), queue.drain())
        assertEquals(3L, queue.dropped)
    }

    @Test
    fun clearForgetsThatItWasWaiting() {
        val queue = OutgoingQueue()
        for (i in 1L..4L) queue.push(delta(i))
        queue.clear()
        assertFalse(queue.push(delta(5)))
        assertEquals(listOf(5L), queue.drain())
    }
}
