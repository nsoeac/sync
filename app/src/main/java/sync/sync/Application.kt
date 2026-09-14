package sync.sync

import android.app.Application
import java.nio.ByteBuffer
import java.util.concurrent.locks.ReentrantLock

class SyncApplication : Application() {
    companion object {
        init {
            System.loadLibrary("sync_native")
        }
    }

    val application: Application = this
    var syncNativePointer = 0L
    var videoFrameHandlerPointer = 0L
    val lock = ReentrantLock()
    private var initialisedNativeResources = false
    external fun allocateObjects()
    external fun handleConfigFrame(buffer: ByteBuffer, size: Int)
    external fun handleVideoFrame(buffer: ByteBuffer, size: Int)

    fun initialiseNativeResources() {
        lock.lock()

        if (!initialisedNativeResources) {
            initialisedNativeResources = true

            assert(syncNativePointer == 0L)
            assert(videoFrameHandlerPointer == 0L)
            allocateObjects()
        }

        lock.unlock()
    }

    val videoHandler = object : VideoHandler {
        override fun handleConfig(buffer: ByteBuffer, size: Int) {
            handleConfigFrame(buffer, size)
        }

        override fun handleVideo(buffer: ByteBuffer, size: Int) {
            handleVideoFrame(buffer, size)
        }

    }
}