package sync.sync

import android.app.Application
import android.os.Environment
import android.util.Log
import kotlinx.coroutines.flow.MutableStateFlow
import java.nio.ByteBuffer
import java.util.concurrent.locks.ReentrantLock

data class SyncApplicationParameters(
    val width: Int,
    val height: Int,
    val dpi: Int,
) {
    init {
        assert(width >= 0)
        assert(height >= 0)
        assert(dpi >= 0)
    }
}

class SyncApplication : Application() {
    companion object {
        const val TAG = "SyncApplication"

        init {
            System.loadLibrary("sync")
        }
    }

    val application: Application = this
    var wrapperPointer = 0L
    var videoFrameHandlerPointer = 0L
    val lock = ReentrantLock()
    var initialisedNativeResources = MutableStateFlow(false)
    external fun initialise(width: Int, height: Int, dpi: Int, externalStoragePath: String)
    external fun handleConfigFrame(buffer: ByteBuffer, offset: Int, size: Int)
    external fun handleVideoFrame(buffer: ByteBuffer, offset: Int, size: Int)
    external fun handleShutdown()

    fun initialiseNativeResources(parameters: SyncApplicationParameters) {
        Log.d(TAG, "Initialising native resources")

        lock.lock()

        if (!initialisedNativeResources.value) {
            initialisedNativeResources.value = true

            assert(wrapperPointer == 0L)
            assert(videoFrameHandlerPointer == 0L)

            val externalStoragePath = Environment.getExternalStorageDirectory()
            initialise(parameters.width, parameters.height, parameters.dpi, externalStoragePath.path)
        }

        lock.unlock()
    }

    val mainActivityLock = ReentrantLock()
    var onNetworkConnected: (() -> Unit)? = null
    var onNetworkDisconnected: (() -> Unit)? = null

    fun onMainActivityCreate(onNetworkConnectedCallback: () -> Unit, onNetworkDisconnectedCallback: () -> Unit) {
        mainActivityLock.lock()
        onNetworkConnected = onNetworkConnectedCallback
        onNetworkDisconnected = onNetworkDisconnectedCallback
        mainActivityLock.unlock()
    }

    fun onMainActivityDestroy() {
        mainActivityLock.lock()
        onNetworkConnected = null
        onNetworkDisconnected = null
        handleShutdown()
        mainActivityLock.unlock()
    }

    fun onConnected() {
        mainActivityLock.lock()
        onNetworkConnected?.invoke()
        mainActivityLock.unlock()
    }

    fun onDisconnected() {
        mainActivityLock.lock()
        onNetworkDisconnected?.invoke()
        mainActivityLock.unlock()
    }

    val videoHandler = object : VideoHandler {
        override fun handleConfig(buffer: ByteBuffer, offset: Int, size: Int) {
            handleConfigFrame(buffer, offset, size)
        }

        override fun handleVideo(buffer: ByteBuffer, offset: Int, size: Int) {
            handleVideoFrame(buffer, offset, size)
        }

    }
}