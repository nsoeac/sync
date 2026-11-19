package sync.sync

import android.Manifest.permission.*
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.media.projection.MediaProjectionManager
import android.os.Bundle
import android.os.Environment
import android.os.Handler
import android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION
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
import androidx.compose.runtime.collectAsState
import kotlinx.coroutines.android.HandlerDispatcher
import kotlinx.coroutines.android.asCoroutineDispatcher
import kotlinx.coroutines.runBlocking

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

    lateinit var handlerDispatcher: HandlerDispatcher

    val hasPermissions = MutableStateFlow(false)
    val permissionsLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { updatePermissionStatuses() }
    val isExternalStorageManager = MutableStateFlow(Environment.isExternalStorageManager())
    val requestExternalStorageManagerPermissionLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { isExternalStorageManager.value = Environment.isExternalStorageManager() }


    fun requestPermissions() {
        permissionsLauncher.launch(permissions)
    }

    fun updatePermissionStatuses() {
        hasPermissions.value = permissions.all({ checkSelfPermission(it) == PERMISSION_GRANTED })
    }

    val serviceConnection = MediaProjectionServiceConnection(
        { isMediaProjectionServiceLaunched.value = true },
        { isMediaProjectionServiceLaunched.value = false }
    )
    val mediaProjectionServiceLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result -> mediaProjectionServiceLaunchCallback(result) }
    val isMediaProjectionServiceLaunched = MutableStateFlow(false)

    val isRecording = MutableStateFlow(false)
    var mediaProjectionState: MediaProjectionState? = null

    fun startMediaProjectionService() {
        Log.v(TAG, "startMediaProjectionService")
        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        mediaProjectionServiceLauncher.launch(mediaProjectionManager.createScreenCaptureIntent())
    }

    fun mediaProjectionServiceLaunchCallback(result: ActivityResult) {
        Log.v(TAG, "mediaProjectionServiceLaunchCallback")
        if (result.resultCode == RESULT_OK && result.data != null) {
            val intent = Intent(this, MediaProjectionService::class.java)
            intent.putExtra("RESULT_CODE", result.resultCode)
            intent.putExtra("DATA", result.data)
            startService(intent)
            if (!bindService(Intent(this, MediaProjectionService::class.java), serviceConnection, 0)) {
                throw RuntimeException("Failed to bind service")
            }
        } else {
            Toast.makeText(this, "Screen capture permission denied", Toast.LENGTH_SHORT).show()
        }
    }

    fun startRecording() {
        Log.v(TAG, "startRecording")
        mediaProjectionState = MediaProjectionState(serviceConnection.service!!.projection!!, application.videoHandler, windowManager.currentWindowMetrics.bounds, resources.configuration.densityDpi)
        isRecording.value = true
        isMediaProjectionServiceLaunched.value = false
    }

    fun stopRecording() {
        Log.v(TAG, "stopRecording")
        val intent = Intent(this, MediaProjectionService::class.java)
        stopService(intent)
        mediaProjectionState!!.stop()
        mediaProjectionState = null
        isRecording.value = false
    }

    lateinit var application: SyncApplication
    lateinit var applicationParameters: SyncApplicationParameters

    val isNetworkConnected = MutableStateFlow(false)

    fun onNetworkConnected() {
        isNetworkConnected.value = true
    }

    fun onNetworkDisconnected() {
        isNetworkConnected.value = false

        if (isRecording.value) {
            runBlocking(handlerDispatcher) {
                stopRecording()
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        handlerDispatcher = Handler(mainLooper).asCoroutineDispatcher()

        application = applicationContext as SyncApplication
        application.onMainActivityCreate(
            { onNetworkConnected() },
            { onNetworkDisconnected() }
        )
        applicationParameters = SyncApplicationParameters(
            windowManager.currentWindowMetrics.bounds.width(),
            windowManager.currentWindowMetrics.bounds.height(),
            resources.configuration.densityDpi
        )

        updatePermissionStatuses()

        enableEdgeToEdge()
        setContent {
            val isExternalStorageManager by this.isExternalStorageManager.collectAsStateWithLifecycle()
            val hasSafePermissions by this.hasPermissions.collectAsStateWithLifecycle()
            val hasPermissions = isExternalStorageManager && hasSafePermissions
            val isMediaProjectionServiceLaunched by this.isMediaProjectionServiceLaunched.collectAsStateWithLifecycle()
            val isNetworkConnected by isNetworkConnected.collectAsStateWithLifecycle()
            val isRecording by this.isRecording.collectAsStateWithLifecycle()
            val nativeResourcesInitialised by application.initialisedNativeResources.collectAsStateWithLifecycle()
            val canStartMediaProjection = !isMediaProjectionServiceLaunched && hasPermissions

            if (hasPermissions && !nativeResourcesInitialised) {
                application.initialiseNativeResources(applicationParameters)
                assert(application.initialisedNativeResources.collectAsState().value)
            }

            if (!isRecording && isMediaProjectionServiceLaunched && isNetworkConnected) {
                startRecording()
                assert(this.isRecording.collectAsState().value)
            }

            SyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(
                            enabled = !hasPermissions,
                            onClick = { requestPermissions() }) {
                            Text("Request permissions")
                        }
                        Button(
                            enabled = !isExternalStorageManager,
                            onClick = {
                                val intent = Intent().setAction(ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)
                                requestExternalStorageManagerPermissionLauncher.launch(intent)
                            }
                        ) {
                            Text("Request external storage permission")
                        }
                        Button(
                            enabled = canStartMediaProjection && !isRecording,
                            onClick = { startMediaProjectionService() }
                        ) {
                            Text("Start recording")
                        }
                        Button(
                            enabled = isRecording,
                            onClick = { stopRecording() }
                        ) {
                            Text("Stop recording")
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
        Log.i(TAG, "Calling onMainActivityDestroy")
        application.onMainActivityDestroy()
        Log.i(TAG, "onMainActivityDestroy finished")
        super.onDestroy()
    }
}