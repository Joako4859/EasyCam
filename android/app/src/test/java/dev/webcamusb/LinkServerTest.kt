package dev.webcamusb

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LinkServerTest {

    @Test
    fun onlyAdbMayConnect() {
        assertTrue(isAllowedPeer(2000)) // shell (adb)
        assertTrue(isAllowedPeer(0)) // adb como root
        assertFalse(isAllowedPeer(10123)) // otra app
        assertFalse(isAllowedPeer(1000))
        assertFalse(isAllowedPeer(-1))
    }
}
