package notsync.notsync

import android.Manifest.permission.ACCESS_LOCAL_NETWORK
import android.Manifest.permission.INTERNET
import android.Manifest.permission.POST_NOTIFICATIONS
import android.app.Application
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.graphics.Rect
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Bundle
import android.util.Log
import android.view.Surface
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.ActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.lifecycle.ViewModel
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.MutableStateFlow
import notsync.notsync.MainActivity.Companion.TAG
import notsync.notsync.ui.theme.NotSyncTheme

class MediaProjectionCallback : MediaProjection.Callback()
class VirtualDisplayCallback : VirtualDisplay.Callback()

class Wrapper {
    private companion object {
        private const val TAG = "Wrapper"
    }

    private var started = false
    private var pointer = 0L
    private val application: SyncApplication
    private external fun externalStart(): Long
    private external fun externalStop()
    private external fun callIntoManagedCode()

    private fun managedCodeFunction() {
        Log.i(TAG, "Called into managedCodeFunction")
    }

    constructor(application: SyncApplication) {
        this.application = application
        callIntoManagedCode()
    }

    fun start() {
        assert(!started)
        pointer = externalStart()
        started = true
    }

    fun stopIfStarted() {
        if (started) {
            externalStop()
            started = false
        }
    }
}

class SyncApplication : Application() {
    private companion object {
        init {
            System.loadLibrary("notsync")
        }
    }

    lateinit var wrapper: Wrapper

    override fun onCreate() {
        super.onCreate()
        wrapper = Wrapper(this)
    }
}

class StreamingThread(val encoder: MediaCodec) : Thread() {
    private val tag = "StreamingThread"

    override fun run() {
        var formatIndex = -1
        val bufferInfo = MediaCodec.BufferInfo()
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, 10_000)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {
                    Log.w(tag, "Got 'try again later'")
                }
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                    Log.w(tag, "Format changed")
                    formatIndex++
                }
                outputBufferIndex >= 0 -> {
                    val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                    if ((encodedData != null) && (bufferInfo.size > 0)) {
                        val timestamp = System.nanoTime()
                        val containsParameterSets = bufferInfo.flags.and(MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (containsParameterSets) {
                            Log.i(tag, "Got parameter sets")
                        } else {
                            Log.i(tag, "Got video frame")
                        }
                    }
                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}

class SyncViewModel : ViewModel() {
    var width = 0
    var height = 0
    lateinit var encoder: MediaCodec
    lateinit var surface: Surface

    fun initialiseEncoder(bounds: Rect) {
        Log.i(TAG, "Initialising encoder")

        width = bounds.width()
        height = bounds.height()
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_HEVC, width, height)
        format.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
        format.setInteger(MediaFormat.KEY_BIT_RATE, 5_000_000)
        format.setInteger(MediaFormat.KEY_FRAME_RATE, 60)
        format.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
        format.setInteger(MediaFormat.KEY_INTRA_REFRESH_PERIOD, 120)
        format.setInteger(MediaFormat.KEY_LATENCY, 1)

        Log.i(TAG, "Creating encoder object")
        encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_HEVC)
        encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)

        Log.i(TAG, "Creating input surface")
        surface = encoder.createInputSurface()

        Log.i(TAG, "Encoder initialised")
    }

    val mediaProjectionConnection = SyncServiceConnection()

    fun startStreaming(bounds: Rect) {
        initialiseEncoder(bounds)
    }
}

class MainActivity : ComponentActivity() {
    companion object {
        const val TAG = "MainActivity"
    }

    val viewModel = SyncViewModel()

    val permissionStatuses = mutableMapOf(
        Pair(INTERNET, MutableStateFlow(false)),
        Pair(ACCESS_LOCAL_NETWORK, MutableStateFlow(false)),
        Pair(POST_NOTIFICATIONS, MutableStateFlow(false))
    )

    fun updatePermissionStatuses() {
        Log.i(TAG, "Updating permissions")

        permissionStatuses.forEach({ (permission, status) ->
            assert(!shouldShowRequestPermissionRationale(permission))
            status.value = checkSelfPermission(permission) == PERMISSION_GRANTED
        })
        hasPermissionsFlow.value = permissionStatuses.all({ (_, status) -> status.value })

        if (hasPermissionsFlow.value) {
            Log.i(TAG, "All permissions granted")
            initialiseStreamingResources()
        } else {
            Log.i(TAG, "Some permissions not granted")
        }
    }

    fun requestPermissions() {
        Log.i(TAG, "Requesting permissions")
        permissionsRequestLauncher.launch(arrayOf(INTERNET, ACCESS_LOCAL_NETWORK, POST_NOTIFICATIONS))
    }

    // Streaming.

    val hasPermissionsFlow = MutableStateFlow(false)
    val isStreamingFlow = MutableStateFlow(false)
    val initialisedStreamingResources = MutableStateFlow(false)
    val screenCaptureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult(), getStartScreenCaptureCallback())
    val permissionsRequestLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions(), { updatePermissionStatuses() })
    lateinit var screenCaptureIntent: Intent

    fun initialiseMediaProjectionService() {
        Log.i(TAG, "Initialising media projection service")

        val bindIntent = Intent(this, MediaProjectionService::class.java)
        if (bindService(bindIntent, viewModel.mediaProjectionConnection, 0)) {
            Log.i(TAG, "Media projection service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }

        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        screenCaptureIntent = mediaProjectionManager.createScreenCaptureIntent()

        Log.i(TAG, "Media projection service initialised")
    }

    fun initialiseStreamingResources() {
        Log.i(TAG, "Initialising streaming resources")

        assert(hasPermissionsFlow.value)

        if (!initialisedStreamingResources.value) {
            initialiseMediaProjectionService()
            initialiseNetworking()

            initialisedStreamingResources.value = true

            Log.i(TAG, "Streaming resources initialised")
        } else {
            Log.w(TAG, "Streaming resources already initialised")
        }
    }

    fun startScreenCapture() {
        screenCaptureLauncher.launch(screenCaptureIntent)
    }

    fun getStartScreenCaptureCallback(): (ActivityResult) -> Unit {
        val startCaptureCallback = { result: ActivityResult ->
            if (result.resultCode == RESULT_OK && result.data != null) {
                val intent = Intent(this, MediaProjectionService::class.java)
                intent.putExtra("RESULT_CODE", result.resultCode)
                intent.putExtra("DATA", result.data)
                val ignored = startForegroundService(intent)
                beginScreenCapture()
            } else {
                throw RuntimeException("Failed to create start screen capture callback")
            }
        }
        return startCaptureCallback
    }

    fun initVideoResources() {
        Log.w(TAG, "Creating virtual display")
        viewModel.mediaProjectionConnection.service.projection.registerCallback(MediaProjectionCallback(), null)
        viewModel.mediaProjectionConnection.service.projection.createVirtualDisplay("Screen", viewModel.width, viewModel.height, resources.configuration.densityDpi, 0, viewModel.surface, VirtualDisplayCallback(), null)
        Log.w(TAG, "Starting encoder")
        viewModel.encoder.start()
        Log.w(TAG, "Encoder started")
    }

    lateinit var streamingThread: StreamingThread

    fun beginScreenCapture() {
        initVideoResources()

        Log.i(TAG, "Starting streaming thread")

        streamingThread = StreamingThread(viewModel.encoder)
        streamingThread.start()
    }

    fun initialiseNetworking() {
        Log.i(TAG, "Initialising networking")
        (application as SyncApplication).wrapper.start()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        updatePermissionStatuses()
        enableEdgeToEdge()
        setContent {
            val hasPermissions by hasPermissionsFlow.collectAsStateWithLifecycle()
            val isStreaming by isStreamingFlow.collectAsStateWithLifecycle()
            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(
                            onClick = { requestPermissions() },
                            enabled = !hasPermissions
                        ) {
                            Text("Request permissions")
                        }
                        Button(
                            onClick = {
                                viewModel.startStreaming(windowManager.currentWindowMetrics.bounds)
                                Log.i(TAG, "Requesting screen capture")

                                screenCaptureLauncher.launch(screenCaptureIntent)

                                isStreamingFlow.value = true
                            },
                            enabled = !isStreaming && hasPermissions
                        ) {
                            Text("Start streaming")
                        }
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        (application as SyncApplication).wrapper.stopIfStarted()
        super.onDestroy()
    }
}