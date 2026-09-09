package notsync.notsync

import android.Manifest.permission.ACCESS_LOCAL_NETWORK
import android.Manifest.permission.INTERNET
import android.Manifest.permission.POST_NOTIFICATIONS
import android.app.Application
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.hardware.display.VirtualDisplay
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Bundle
import android.util.Log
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

class MainActivity : ComponentActivity() {
    companion object {
        const val TAG = "MainActivity"
    }

    val permissions = mutableMapOf(
        Pair(INTERNET, MutableStateFlow(false)),
        Pair(ACCESS_LOCAL_NETWORK, MutableStateFlow(false)),
        Pair(POST_NOTIFICATIONS, MutableStateFlow(false))
    )

    fun updatePermissionStatuses() {
        Log.i(TAG, "Updating permissions")

        permissions.forEach({ (permission, status) ->
            assert(!shouldShowRequestPermissionRationale(permission))
            status.value = checkSelfPermission(permission) == PERMISSION_GRANTED
        })
        hasPermissionsFlow.value = permissions.all({ (_, status) -> status.value })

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
    val isCapturingFlow = MutableStateFlow(false)
    val initialisedStreamingResources = MutableStateFlow(false)
    val captureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult(), getCaptureCallback())
    val permissionsRequestLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions(), { updatePermissionStatuses() })
    val connection = SyncServiceConnection()

    fun initialiseProjection() {
        Log.i(TAG, "Initialising media projection service")

        val intent = Intent(this, MediaProjectionService::class.java)
        if (bindService(intent, connection, 0)) {
            Log.i(TAG, "Media projection service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }
    }

    fun initialiseStreamingResources() {
        Log.i(TAG, "Initialising streaming resources")

        assert(hasPermissionsFlow.value)

        if (!initialisedStreamingResources.value) {
            initialiseProjection()
            initialiseNetworking()

            initialisedStreamingResources.value = true

            Log.i(TAG, "Streaming resources initialised")
        } else {
            Log.w(TAG, "Streaming resources already initialised")
        }
    }

    fun startCapture() {
        Log.i(TAG, "Starting screen capture")
        val projectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        val intent = projectionManager.createScreenCaptureIntent()
        captureLauncher.launch(intent)
        isCapturingFlow.value = true
    }

    fun getCaptureCallback(): (ActivityResult) -> Unit {
        val callback = { result: ActivityResult ->
            if (result.resultCode == RESULT_OK && result.data != null) {
                val intent = Intent(this, MediaProjectionService::class.java)
                intent.putExtra("RESULT_CODE", result.resultCode)
                intent.putExtra("DATA", result.data)
                val ignored = startForegroundService(intent)
            } else {
                throw RuntimeException("Failed to create start screen capture callback")
            }
        }
        return callback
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
            val isCapturing by isCapturingFlow.collectAsStateWithLifecycle()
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
                            onClick = { startCapture() },
                            enabled = !isCapturing && hasPermissions
                        ) {
                            Text("Start screen capture")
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