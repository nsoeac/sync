package notsync.notsync

import android.Manifest
import android.app.Application
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_DENIED
import android.content.pm.PackageManager.PERMISSION_GRANTED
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

class Wrapper {
    companion object {
        private const val TAG = "Wrapper"
    }

    private external fun externalStart(): Long
    private external fun externalStop()
    private external fun callIntoManagedCode()

    private var started = false
    private var pointer = 0L
    private val application: SyncApplication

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

    private fun managedCodeFunction() {
        Log.i(TAG, "Called into managedCodeFunction")
    }
}

class SyncApplication : Application() {
    companion object {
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
        private val networkPermissions = arrayOf(Manifest.permission.INTERNET, Manifest.permission.ACCESS_LOCAL_NETWORK)
        private val postNotificationsPermission = arrayOf(Manifest.permission.POST_NOTIFICATIONS)
        private const val TAG = "MainActivity"
    }

    // Permissions.

    lateinit var networkPermissionsRequiringRationale: List<String>
    var doesPostNotificationsPermissionRequireRationale: Boolean = true

    fun initialiseConstants() {
        networkPermissionsRequiringRationale = networkPermissions.filter({ permissionString -> shouldShowRequestPermissionRationale(permissionString) })
        doesPostNotificationsPermissionRequireRationale = shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS)
    }

    val internetPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)
    val localNetworkPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)
    val postNotificationsPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)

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

    fun startNetworking() {
        assert(hasNetworkPermissions())
        Log.i(TAG, "Starting networking")
        (application as SyncApplication).wrapper.start()
    }

    val hasStartedStreamingFlow = MutableStateFlow(false)
    val screenCaptureLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult(), getStartScreenCaptureCallback())
    val mediaProjectionConnection = SyncServiceConnection()

    fun bindMediaProjectionService() {
        Log.i(TAG, "Binding media projection service")
        assert(hasPostNotificationsPermission())
        val intent = Intent(this, MediaProjectionService::class.java)
        if (bindService(intent, mediaProjectionConnection, 0)) {
            Log.i(TAG, "Media projection service bound")
        } else {
            throw RuntimeException("Failed to bind service")
        }
    }

    fun startMediaProjectionService() {
        bindMediaProjectionService()
        Log.i(TAG, "Starting media projection service")
        val mediaProjectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        val intent = mediaProjectionManager.createScreenCaptureIntent()
        screenCaptureLauncher.launch(intent)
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

    fun startStreaming() {
        Log.i(TAG, "Starting streaming")
        hasStartedStreamingFlow.value = true
        startNetworking()
        startMediaProjectionService()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        initialiseConstants()
        setNetworkPermissionStatuses()
        setPostNotificationPermissionStatus()
        if (hasNetworkPermissions() && hasPostNotificationsPermission()) {
            Log.i(TAG, "Starting streaming before entering Composables")
            startStreaming()
        }
        enableEdgeToEdge()
        setContent {
            val internetPermissionStatus by internetPermissionStatusFlow.collectAsStateWithLifecycle()
            val localNetworkPermissionStatus by localNetworkPermissionStatusFlow.collectAsStateWithLifecycle()
            val postNotificationsPermissionStatus by postNotificationsPermissionStatusFlow.collectAsStateWithLifecycle()
            val hasStartedStreaming by hasStartedStreamingFlow.collectAsStateWithLifecycle()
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