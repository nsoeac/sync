package sync.sync

import android.app.Application
import java.nio.ByteBuffer

class SyncApplication : Application() {
    companion object {
        init {
            System.loadLibrary("sync_native")
        }
    }

    val application: Application = this
    var pointer = 0L
    external fun createObject(): Long
    external fun handleConfigFrame(pointer: Long, buffer: ByteBuffer, size: Int)
    external fun handleVideoFrame(pointer: Long, buffer: ByteBuffer, size: Int)

    fun initialiseNativeResources() {
        assert(pointer == 0L)
        pointer = createObject()
    }

    val videoHandler = object : VideoHandler {
        override fun handleConfig(buffer: ByteBuffer, size: Int) {
            handleConfigFrame(pointer, buffer, size)
        }

        override fun handleVideo(buffer: ByteBuffer, size: Int) {
            handleVideoFrame(pointer, buffer, size)
        }

    }
}