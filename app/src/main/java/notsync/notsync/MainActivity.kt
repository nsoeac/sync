package notsync.notsync

import android.Manifest
import android.app.Application
import android.content.pm.PackageManager.PERMISSION_DENIED
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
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
    private val application: notsync.notsync.Application

    constructor(application: notsync.notsync.Application) {
        this.application = application
        callIntoManagedCode()
    }

    fun isStarted(): Boolean {
        return started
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

class Application : Application() {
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
    }

    lateinit var networkPermissionsRequiringRationale: List<String>
    val internetPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)
    val localNetworkPermissionStatusFlow = MutableStateFlow(PERMISSION_DENIED)

    fun hasNetworkPermissions(): Boolean {
        return (internetPermissionStatusFlow.value == PERMISSION_GRANTED) && (localNetworkPermissionStatusFlow.value == PERMISSION_GRANTED)
    }

    val permissionsRequestLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions(), {
        checkNetworkPermissions()

        if (hasNetworkPermissions()) {
            startNetworking()
        }
    })

    fun checkNetworkPermissions() {
        internetPermissionStatusFlow.value = checkSelfPermission(Manifest.permission.INTERNET)
        localNetworkPermissionStatusFlow.value = checkSelfPermission(Manifest.permission.ACCESS_LOCAL_NETWORK)
    }

    fun requestNetworkPermissions() {
        if (networkPermissionsRequiringRationale.isNotEmpty()) {
            TODO("Handle permissions requiring rationale")
        }

        permissionsRequestLauncher.launch(networkPermissions)
    }

    fun startNetworking() {
        (application as notsync.notsync.Application).wrapper.start()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        networkPermissionsRequiringRationale = networkPermissions.filter({ permissionString ->
            shouldShowRequestPermissionRationale(permissionString)
        })

        checkNetworkPermissions()

        if (hasNetworkPermissions()) {
            startNetworking()
        }

        enableEdgeToEdge()
        setContent {
            val internetPermissionStatus by internetPermissionStatusFlow.collectAsStateWithLifecycle()
            val localNetworkPermissionStatus by localNetworkPermissionStatusFlow.collectAsStateWithLifecycle()
            val hasNetworkPermissions = { (internetPermissionStatus == PERMISSION_GRANTED) && (localNetworkPermissionStatus == PERMISSION_GRANTED) }

            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Column(modifier = Modifier.padding(innerPadding)) {
                        Button(onClick = { requestNetworkPermissions() }, enabled = !hasNetworkPermissions()) {
                            Text("Request network permissions")
                        }
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        (application as notsync.notsync.Application).wrapper.stopIfStarted()
        super.onDestroy()
    }
}