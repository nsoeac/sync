package sync.sync

import android.Manifest.permission.*
import android.app.Application
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.media.projection.MediaProjectionManager
import android.os.Bundle
import android.util.Log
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
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.MutableStateFlow
import sync.sync.ui.theme.SyncTheme
import java.nio.ByteBuffer

data class EncoderConfig(val width: Int, val height: Int, val dpi: Int)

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

class MainActivity : ComponentActivity() {
    companion object {
        val permissions = arrayOf(
            POST_NOTIFICATIONS,
            INTERNET,
            ACCESS_LOCAL_NETWORK
        )
    }

    lateinit var viewModel: SyncViewModel
    val permissionsStatus = MutableStateFlow(false)
    val permissionsLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { permissionCallback() }
    val captureStatus = MutableStateFlow(false)
    val captureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result -> captureCallback(result) }
    lateinit var application: SyncApplication

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        application = applicationContext as SyncApplication
        viewModel = SyncViewModel(application.videoHandler)

        bindProjectionService()

        permissionsStatus.value = permissions.all { checkSelfPermission(it) == PERMISSION_GRANTED }
        val encoderConfig = getEncoderConfig()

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
                            enabled = !capturing && hasPermissions,
                            onClick = { startCapture() }
                        ) {
                            Text("Start capture")
                        }
                        Button(
                            enabled = connected && !isRecording,
                            onClick = {
                                application.initialiseNativeResources()
                                viewModel.startRecording(encoderConfig)
                            }
                        ) {
                            Text("Start recording")
                        }
                    }
                }
            }
        }
    }

    fun getEncoderConfig(): EncoderConfig {
        val dims = windowManager.currentWindowMetrics.bounds
        val width = dims.width()
        val height = dims.height()
        val encoderConfig = EncoderConfig(width, height, resources.configuration.densityDpi)
        return encoderConfig
    }

    fun requestPermissions() {
        permissionsLauncher.launch(permissions)
    }

    fun bindProjectionService() {
        if (bindService(Intent(this, ProjectionService::class.java), viewModel.connection, 0)) {
            Log.i("Main Activity", "Service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }
    }

    fun startCapture() {
        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        captureLauncher.launch(mediaProjectionManager.createScreenCaptureIntent())
    }

    fun permissionCallback() {
        permissionsStatus.value = permissions.all { checkSelfPermission(it) == PERMISSION_GRANTED }
    }

    fun captureCallback(result: ActivityResult) {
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
    }
}