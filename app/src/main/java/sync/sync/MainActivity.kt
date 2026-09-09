package sync.sync

import android.Manifest.permission.POST_NOTIFICATIONS
import android.app.Activity
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.ComponentName
import android.content.Intent
import android.content.ServiceConnection
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.content.pm.ServiceInfo
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Binder
import android.os.Bundle
import android.os.IBinder
import android.util.Log
import android.view.Surface
import android.widget.Toast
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
import androidx.core.app.NotificationCompat
import androidx.lifecycle.ViewModel
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.MutableStateFlow
import sync.sync.ui.theme.SyncTheme

class ProjectionService : Service() {
    private companion object {
        const val CHANNEL_ID = 1
        const val CHANNEL_ID_STRING = "1"
        const val TAG = "ProjectionService"
    }

    lateinit var projection: MediaProjection
    private val binder = ProjectionServiceBinder(this)

    override fun onBind(intent: Intent?): IBinder {
        return binder
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        Log.i(TAG, "Service starting")

        if (intent == null) {
            throw RuntimeException("Unexpected missing intent")
        }

        val resultCode = intent.getIntExtra("RESULT_CODE", Activity.RESULT_CANCELED)
        if (resultCode != Activity.RESULT_OK) {
            throw RuntimeException("Unexpected resultCode $resultCode")
        }
        val data = intent.getParcelableExtra("DATA", Intent::class.java) ?: throw RuntimeException("Unexpected null data")

        val channel = NotificationChannel(CHANNEL_ID_STRING, "Sync Capture", NotificationManager.IMPORTANCE_DEFAULT)
        val manager = getSystemService(NotificationManager::class.java) ?: throw RuntimeException("Missing Notification Manager")
        manager.createNotificationChannel(channel)
        val notification = NotificationCompat.Builder(this, CHANNEL_ID_STRING)
            .setContentTitle("Capturing screen")
            .setContentText("Capturing screen")
            .setSmallIcon(R.drawable.ic_launcher_foreground)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setChannelId(CHANNEL_ID_STRING)
            .build()

        startForeground(CHANNEL_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
        val projectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        projection = projectionManager.getMediaProjection(resultCode, data) ?: throw Exception("Failed to get media projection")

        Log.i("Media Projection Service", "Service started")

        return START_NOT_STICKY
    }
}

class ProjectionServiceConnection : ServiceConnection {
    var connected = MutableStateFlow(false)
    var service = ProjectionService()

    override fun onServiceConnected(name: ComponentName?, serviceBinder: IBinder?) {
        val binder = serviceBinder as ProjectionServiceBinder
        this.service = binder.service
        connected.value = true

        Log.i("Media Projection Service Connection", "Service connected")
    }

    override fun onServiceDisconnected(name: ComponentName?) {
        connected.value = false
        Log.i("Media Projection Service Connection", "Service disconnected")
    }
}

class ProjectionServiceBinder(val service: ProjectionService) : Binder()

data class EncoderConfig(
    val width: Int,
    val height: Int,
    val dpi: Int
)

class MediaProjectionCallback : MediaProjection.Callback()
class VirtualDisplayCallback : VirtualDisplay.Callback()

class EncodingThread(val encoder: MediaCodec) : Thread() {
    companion object {
        const val TAG = "EncodingThread"
    }

    override fun run() {
        val bufferInfo = MediaCodec.BufferInfo()
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, 10_000)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {
                    Log.w(TAG, "Try again later")
                }
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                    Log.w(TAG, "Format changed")
                }
                outputBufferIndex >= 0 -> {
                    Log.w(TAG, "Got frame")
                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}

class SyncViewModel : ViewModel() {
    companion object {
        const val TAG = "SyncViewModel"
    }

    val connection = ProjectionServiceConnection()
    val isRecording = MutableStateFlow(false)
    lateinit var config: EncoderConfig
    lateinit var encoder: MediaCodec
    lateinit var surface: Surface
    lateinit var projection: MediaProjection
    lateinit var encodingThread: EncodingThread

    fun initVideoResources() {
        Log.w(TAG, "Creating format with width ${config.width} and height ${config.height} and DPI ${config.dpi}")
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_HEVC, config.width, config.height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, 5_000_000)
            setInteger(MediaFormat.KEY_FRAME_RATE, 60)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
            setInteger(MediaFormat.KEY_INTRA_REFRESH_PERIOD, 120)
            setInteger(MediaFormat.KEY_LATENCY, 1)
        }
        Log.w(TAG, "Creating encoder")
        encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_HEVC)
        encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        Log.w(TAG, "Encoder created")
        surface = encoder.createInputSurface()
    }

    fun startRecording(config: EncoderConfig) {
        projection = connection.service.projection
        this.config = config
        initVideoResources()
        encodingThread = EncodingThread(encoder)
        encoder.start()
        projection.registerCallback(MediaProjectionCallback(), null)
        projection.createVirtualDisplay("Screen", config.width, config.height, config.dpi, 0, surface, VirtualDisplayCallback(), null)
        Log.w(TAG, "Recording started")
        encodingThread.start()
        Log.w(TAG, "Encoding thread started")
        isRecording.value = true
    }
}

class MainActivity : ComponentActivity() {
    val viewModel = SyncViewModel()

    val permissionsStatus = MutableStateFlow(false)
    val permissionsLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions(),
        fun(permissionMap: Map<String, Boolean>) { permissionsStatus.value = permissionMap.getValue(POST_NOTIFICATIONS) })

    fun requestPermissions() {
        permissionsLauncher.launch(arrayOf(POST_NOTIFICATIONS))
    }

    fun bindProjectionService() {
        if (bindService(Intent(this, ProjectionService::class.java), viewModel.connection, 0)) {
            Log.i("Main Activity", "Service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }
    }

    val captureStatus = MutableStateFlow(false)
    val captureLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult(),
        fun(result: ActivityResult) {
            if (result.resultCode == RESULT_OK && result.data != null) {
                val intent = Intent(this, ProjectionService::class.java)
                intent.putExtra("RESULT_CODE", result.resultCode)
                intent.putExtra("DATA", result.data)
                startService(intent)
                captureStatus.value = true
            } else {
                Toast.makeText(this, "Screen capture permission denied", Toast.LENGTH_SHORT).show()
                captureStatus.value = false
            }
        })

    fun startCapture() {
        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        captureLauncher.launch(mediaProjectionManager.createScreenCaptureIntent())
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        bindProjectionService()

        permissionsStatus.value = checkSelfPermission(POST_NOTIFICATIONS) == PERMISSION_GRANTED
        val dims = windowManager.currentWindowMetrics.bounds
        val encoderConfig = EncoderConfig(
            dims.width(),
            dims.height(),
            resources.configuration.densityDpi
        )

        enableEdgeToEdge()
        setContent {
            val hasPermissions by permissionsStatus.collectAsStateWithLifecycle()
            val capturing by captureStatus.collectAsStateWithLifecycle()
            val connected by viewModel.connection.connected.collectAsStateWithLifecycle()
            val isRecording by viewModel.isRecording.collectAsStateWithLifecycle()

            SyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(
                            enabled = !hasPermissions,
                            onClick = { requestPermissions() }) {
                            Text("Request permissions")
                        }
                        Button(
                            enabled = !capturing,
                            onClick = { startCapture() }
                        ) {
                            Text("Start capture")
                        }
                        Button(
                            enabled = connected && !isRecording,
                            onClick = { viewModel.startRecording(encoderConfig) }
                        ) {
                            Text("Start recording")
                        }
                    }
                }
            }
        }
    }
}