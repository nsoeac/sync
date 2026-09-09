package sync.sync

import android.Manifest.permission.POST_NOTIFICATIONS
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

data class EncoderConfig(val width: Int, val height: Int, val dpi: Int)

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