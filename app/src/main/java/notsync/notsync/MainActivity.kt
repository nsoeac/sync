package notsync.notsync

import android.Manifest
import android.app.Application
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_DENIED
import android.content.pm.PackageManager.PERMISSION_GRANTED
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
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.MutableStateFlow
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

class MainActivity : ComponentActivity() {
    companion object {
        val networkPermissions = arrayOf(Manifest.permission.INTERNET, Manifest.permission.ACCESS_LOCAL_NETWORK)
        val postNotificationsPermission = arrayOf(Manifest.permission.POST_NOTIFICATIONS)
        const val TAG = "MainActivity"
    }

    // Permissions.

    lateinit var networkPermissionsRequiringRationale: List<String>
    var doesPostNotificationsPermissionRequireRationale: Boolean = true
    val internetPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)
    val localNetworkPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)
    val postNotificationsPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)

    fun initialiseConstants() {
        networkPermissionsRequiringRationale = networkPermissions.filter({ permissionString -> shouldShowRequestPermissionRationale(permissionString) })
        doesPostNotificationsPermissionRequireRationale = shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS)
    }

    fun hasNetworkPermissions(): Boolean {
        return (internetPermissionStatusFlow.value == PERMISSION_GRANTED) && (localNetworkPermissionStatusFlow.value == PERMISSION_GRANTED)
    }

    fun setNetworkPermissionStatuses() {
        internetPermissionStatusFlow.value = checkSelfPermission(Manifest.permission.INTERNET)
        localNetworkPermissionStatusFlow.value = checkSelfPermission(Manifest.permission.ACCESS_LOCAL_NETWORK)
    }

    fun hasPostNotificationsPermission(): Boolean {
        return postNotificationsPermissionStatusFlow.value == PERMISSION_GRANTED
    }

    fun setPostNotificationPermissionStatus() {
        postNotificationsPermissionStatusFlow.value = checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
    }

    fun requestNetworkPermissions() {
        Log.i(TAG, "Requesting network permissions")
        if (networkPermissionsRequiringRationale.isNotEmpty()) {
            TODO("Handle permissions requiring rationale")
        }
        permissionsRequestLauncher.launch(networkPermissions)
    }

    fun requestPostNotificationsPermission() {
        Log.i(TAG, "Requesting post notifications permission")
        if (doesPostNotificationsPermissionRequireRationale) {
            TODO("Handle permissions requiring rationale")
        } else {
            permissionsRequestLauncher.launch(postNotificationsPermission)
        }
    }

    // Streaming.

    val hasStartedStreamingFlow = MutableStateFlow(false)
    val hasInitialisedMediaProjectServiceFlow = MutableStateFlow(false)
    val screenCaptureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult(), getStartScreenCaptureCallback())
    val mediaProjectionConnection = SyncServiceConnection()
    val permissionsRequestLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions(), { permissionMap ->
        if (permissionMap.keys.contains(Manifest.permission.POST_NOTIFICATIONS)) {
            Log.d(TAG, "Callback for requesting post notifications permission called")
            setPostNotificationPermissionStatus()
        } else {
            Log.d(TAG, "Callback for network permission called")
            assert(permissionMap.keys.containsAll(networkPermissions.toSet()))
            setNetworkPermissionStatuses()
        }
    })
    lateinit var screenCaptureIntent: Intent
    lateinit var encoder: MediaCodec
    lateinit var surface: Surface
    var width = 0
    var height = 0

    fun initialiseMediaProjectionService() {
        if (!hasInitialisedMediaProjectServiceFlow.value) {
            Log.i(TAG, "Binding media projection service")
            assert(hasPostNotificationsPermission())
            val bindIntent = Intent(this, MediaProjectionService::class.java)
            if (bindService(bindIntent, mediaProjectionConnection, 0)) {
                Log.i(TAG, "Media projection service bound")
            } else {
                throw RuntimeException("Failed to bind service")
            }

            Log.i(TAG, "Starting media projection service")
            val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
            screenCaptureIntent = mediaProjectionManager.createScreenCaptureIntent()

            hasInitialisedMediaProjectServiceFlow.value = true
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
            } else {
                throw RuntimeException("Failed to create start screen capture callback")
            }
        }
        return startCaptureCallback
    }

    fun initVideoResources() {
        Log.w(TAG, "Creating input surface")
        mediaProjectionConnection.service.projection.registerCallback(MediaProjectionCallback(), null)
        surface = encoder.createInputSurface()
        mediaProjectionConnection.service.projection.createVirtualDisplay("Screen", width, height, resources.configuration.densityDpi, 0, surface, VirtualDisplayCallback(), null)
        Log.w(TAG, "Starting encoder")
        encoder.start()
        Log.w(TAG, "Encoder started")
    }

    lateinit var streamingThread: StreamingThread

    fun startStreaming() {
        Log.i(TAG, "Starting streaming")
        assert(!hasStartedStreamingFlow.value)
        hasStartedStreamingFlow.value = true
        assert(mediaProjectionConnection.connected)
        streamingThread = StreamingThread(encoder)
        streamingThread.start()
    }

    fun initialiseEncoder() {
        width = windowManager.currentWindowMetrics.bounds.width()
        height = windowManager.currentWindowMetrics.bounds.height()
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_HEVC, width, height)
        format.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
        format.setInteger(MediaFormat.KEY_BIT_RATE, 5_000_000)
        format.setInteger(MediaFormat.KEY_FRAME_RATE, 60)
        format.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
        format.setInteger(MediaFormat.KEY_INTRA_REFRESH_PERIOD, 120)
        format.setInteger(MediaFormat.KEY_LATENCY, 1)
        Log.w(TAG, "Creating encoder")
        encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_HEVC)
        encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        Log.w(TAG, "Encoder created")
    }

    fun initialiseNetworking() {
        assert(hasNetworkPermissions())
        Log.i(TAG, "Starting networking")
        (application as SyncApplication).wrapper.start()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        initialiseConstants()
        if (hasPostNotificationsPermission()) {
            initialiseMediaProjectionService()
        }
        initialiseEncoder()
        initialiseNetworking()
        setNetworkPermissionStatuses()
        setPostNotificationPermissionStatus()
        enableEdgeToEdge()
        setContent {
            val internetPermissionStatus by internetPermissionStatusFlow.collectAsStateWithLifecycle()
            val localNetworkPermissionStatus by localNetworkPermissionStatusFlow.collectAsStateWithLifecycle()
            val postNotificationsPermissionStatus by postNotificationsPermissionStatusFlow.collectAsStateWithLifecycle()
            val hasStartedStreaming by hasStartedStreamingFlow.collectAsStateWithLifecycle()
            val hasInitialisedMediaProjectionService by hasInitialisedMediaProjectServiceFlow.collectAsStateWithLifecycle()
            val hasNetworkPermissions = { (internetPermissionStatus == PERMISSION_GRANTED) && (localNetworkPermissionStatus == PERMISSION_GRANTED) }
            val hasPostNotificationsPermission = { postNotificationsPermissionStatus == PERMISSION_GRANTED }
            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(
                            onClick = { requestNetworkPermissions() },
                            enabled = !hasNetworkPermissions()
                        ) {
                            Text("Request network permissions")
                        }
                        Button(
                            onClick = { requestPostNotificationsPermission() },
                            enabled = !hasPostNotificationsPermission()
                        ) {
                            Text("Request post notifications permission")
                        }
                        Button(
                            onClick = {
                                Log.i(TAG, "'Start streaming' button clicked")
                                startStreaming()
                            },
                            enabled = !hasStartedStreaming && hasNetworkPermissions() && hasPostNotificationsPermission()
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