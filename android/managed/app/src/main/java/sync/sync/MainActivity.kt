package sync.sync

import android.Manifest.permission.*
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
    companion object {
        const val TAG = "MainActivity"
        val permissions = arrayOf(
            POST_NOTIFICATIONS,
            INTERNET,
            ACCESS_LOCAL_NETWORK,
            NEARBY_WIFI_DEVICES
        )
    }

    lateinit var viewModel: SyncViewModel
    val permissionsStatus = MutableStateFlow(false)
    val permissionsLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { permissionCallback() }
    val captureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result -> captureCallback(result) }
    lateinit var application: SyncApplication
    lateinit var applicationParameters: SyncApplicationParameters

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        application = applicationContext as SyncApplication
        application.onMainActivityCreate(
            { viewModel.onNetworkConnected() },
            { viewModel.onNetworkDisconnected() }
        )

        applicationParameters = SyncApplicationParameters(
            windowManager.currentWindowMetrics.bounds.width(),
            windowManager.currentWindowMetrics.bounds.height(),
            resources.configuration.densityDpi
        )

        viewModel = SyncViewModel(application.videoHandler, { getEncoderConfig() })

        bindProjectionService()

        permissionsStatus.value = permissions.all { checkSelfPermission(it) == PERMISSION_GRANTED }

        if (!permissionsStatus.value) {
            Log.w(TAG, "Does not have permissions on startup")
        }

        if (permissionsStatus.value) {
            application.initialiseNativeResources(applicationParameters)
        }

        enableEdgeToEdge()
        setContent {
            val hasPermissions by permissionsStatus.collectAsStateWithLifecycle()
            val isMediaProjectionServiceConnected by viewModel.mediaProjectionServiceConnected.collectAsStateWithLifecycle()
            val isNetworkConnected by viewModel.networkConnected.collectAsStateWithLifecycle()
            val isRecording by viewModel.recording.collectAsStateWithLifecycle()
            val canStartMediaProjection = !isMediaProjectionServiceConnected && hasPermissions
            val canStartRecording = !isRecording && isMediaProjectionServiceConnected
            SyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(
                            enabled = !hasPermissions,
                            onClick = { requestPermissions() }) {
                            Text("Request permissions")
                        }
                        Button(
                            enabled = canStartMediaProjection,
                            onClick = { startMediaProjection() }
                        ) {
                            Text("Start media projection")
                        }
                        if (!isRecording) {
                            Button(
                                enabled = canStartRecording,
                                onClick = { viewModel.startRecording() }
                            ) {
                                Text("Start recording")
                            }
                        } else {
                            Button(
                                onClick = { viewModel.stopRecording() }
                            ) {
                                Text("Stop recording")
                            }
                        }
                        if (isNetworkConnected) {
                            Text("Connected to another device")
                        } else {
                            Text("Not connected to any other device")
                        }
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        application.onMainActivityDestroy()
        super.onDestroy()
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
        if (bindService(Intent(this, MediaProjectionService::class.java), viewModel.mediaProjection.serviceConnection, 0)) {
            Log.i("Main Activity", "Service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }
    }

    fun startMediaProjection() {
        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        captureLauncher.launch(mediaProjectionManager.createScreenCaptureIntent())
    }

    fun permissionCallback() {
        permissionsStatus.value = permissions.all { checkSelfPermission(it) == PERMISSION_GRANTED }

        if (permissionsStatus.value) {
            application.initialiseNativeResources(applicationParameters)
        }
    }

    fun captureCallback(result: ActivityResult) {
        if (result.resultCode == RESULT_OK && result.data != null) {
            val intent = Intent(this, MediaProjectionService::class.java)
            intent.putExtra("RESULT_CODE", result.resultCode)
            intent.putExtra("DATA", result.data)
            startService(intent)
        } else {
            Toast.makeText(this, "Screen capture permission denied", Toast.LENGTH_SHORT).show()
        }
    }
}