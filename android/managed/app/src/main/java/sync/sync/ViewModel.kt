package sync.sync

import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.os.Handler
import android.os.HandlerThread
import android.util.Log
import android.view.Surface
import androidx.lifecycle.ViewModel
import kotlinx.coroutines.android.HandlerDispatcher
import kotlinx.coroutines.android.asCoroutineDispatcher
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.runBlocking

class MediaProjectionCallback : MediaProjection.Callback()
class VirtualDisplayCallback : VirtualDisplay.Callback()

class SyncViewModel(
    val videoHandler: VideoHandler,
    val getEncoderConfig: () -> EncoderConfig
) : ViewModel() {
    companion object {
        const val TAG = "SyncViewModel"
    }

    val networkConnected = MutableStateFlow(false)
    val serviceConnection = ProjectionServiceConnection({ onServiceConnected() })
    val isRecording = MutableStateFlow(false)
    val handlerThread = HandlerThread("ViewModelHandler")
    private val handlerDispatcher: HandlerDispatcher
    lateinit var config: EncoderConfig
    lateinit var encoder: MediaCodec
    lateinit var projection: MediaProjection
    lateinit var encodingThread: EncodingThread
    private var surface: Surface? = null
    private var virtualDisplay: VirtualDisplay? = null

    init {
        handlerThread.start()
        handlerDispatcher = Handler(handlerThread.looper).asCoroutineDispatcher()
    }

    fun initVideoResources() {
        Log.w(TAG, "Creating format with width ${config.width} and height ${config.height} and DPI ${config.dpi}")
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_HEVC, config.width, config.height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, 5_000_000)
            setInteger(MediaFormat.KEY_FRAME_RATE, 60)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
            setInteger(MediaFormat.KEY_INTRA_REFRESH_PERIOD, 120)
            setInteger(MediaFormat.KEY_LATENCY, 0)
        }
        Log.w(TAG, "Creating encoder")
        encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_HEVC)
        encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        Log.w(TAG, "Encoder created")
        surface = encoder.createInputSurface()
    }

    fun startRecording(config: EncoderConfig) {
        projection = serviceConnection.service.projection
        this.config = config
        initVideoResources()
        encodingThread = EncodingThread(encoder, videoHandler)
        encoder.start()
        projection.registerCallback(MediaProjectionCallback(), null)
        virtualDisplay = projection.createVirtualDisplay("Screen", config.width, config.height, config.dpi, 0, surface, VirtualDisplayCallback(), null) ?: throw Exception("Failed to create virtual display")
        Log.w(TAG, "Recording started")
        encodingThread.start()
        Log.w(TAG, "Encoding thread started")
        isRecording.value = true
    }

    fun onServiceConnected() {
        if (isRecording.value) {
            Log.i(TAG, "Already recording when service connected")
            return
        }

        if (!networkConnected.value) {
            Log.i(TAG, "Network not connected when service connected")
            return
        }

        startRecording(getEncoderConfig())
    }

    fun stopRecording() {
        Log.i(TAG, "Stopping recording")

        if (!isRecording.value) {
            Log.i(TAG, "Not stopping recording as not recording")
            return
        }

        isRecording.value = false

        Log.i(TAG, "\tReleasing virtual display")

        virtualDisplay!!.release()
        virtualDisplay = null

        Log.i(TAG, "\tStopping and releasing MediaCodec")

        encoder.stop()
        encoder.release()

        Log.i(TAG, "\tJoining EncodingThread")

        encodingThread.join()

        Log.i(TAG, "\tReleasing surface")

        surface!!.release()
        surface = null

        Log.i(TAG, "\tStopping projection")

        projection.stop()

        Log.i(TAG, "\tRecording stopped")
    }

    fun onNetworkDisconnected() {
        runBlocking(handlerDispatcher) {
            Log.v(TAG, "Handling onNetworkDisconnected")

            networkConnected.value = false

            stopRecording()
        }
    }

    fun onNetworkConnected() {
        runBlocking(handlerDispatcher) {
            Log.v(TAG, "Handling onNetworkConnected")

            networkConnected.value = true

            if (isRecording.value) {
                Log.i(TAG, "Already recording when network connected")
                return@runBlocking
            }

            if (!serviceConnection.connected.value) {
                Log.i(TAG, "Service not connected when network connected")
                return@runBlocking
            }

            startRecording(getEncoderConfig())
        }
    }
}