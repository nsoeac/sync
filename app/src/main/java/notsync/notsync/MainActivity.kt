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

    constructor(application: notsync.notsync.Application) {
        this.application = application
        pointer = init()
        callIntoManagedCode()
    }

    private val pointer: Long
    val application: notsync.notsync.Application

    private external fun init(): Long
    private external fun stop()
    private external fun callIntoManagedCode()

    fun managedCodeFunction() {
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

    val networkPermissionsRequiringRationale = networkPermissions.filter({ permissionString ->
        shouldShowRequestPermissionRationale(permissionString)
    })
    val hasInternetPermissionFlow = MutableStateFlow(PERMISSION_DENIED)
    val hasAccessLocalNetworkPermissionFlow = MutableStateFlow(PERMISSION_DENIED)

    val permissionsRequestLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions(), {
        checkNetworkPermissions()
    })

    fun checkNetworkPermissions() {
        hasInternetPermissionFlow.value = checkSelfPermission(Manifest.permission.INTERNET)
        hasAccessLocalNetworkPermissionFlow.value = checkSelfPermission(Manifest.permission.ACCESS_LOCAL_NETWORK)
    }

    fun requestNetworkPermissions() {
        if (networkPermissionsRequiringRationale.isNotEmpty()) {
            TODO("Handle permissions requiring rationale")
        }

        permissionsRequestLauncher.launch(networkPermissions)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        checkNetworkPermissions()

        enableEdgeToEdge()
        setContent {
            val hasInternetPermission by hasInternetPermissionFlow.collectAsStateWithLifecycle()
            val hasAccessLocalNetworkPermission by hasAccessLocalNetworkPermissionFlow.collectAsStateWithLifecycle()

            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Text("Android", Modifier.padding(innerPadding))
                    Button(
                        onClick = { requestNetworkPermissions() },
                        enabled = (hasInternetPermission == PERMISSION_GRANTED) && (hasAccessLocalNetworkPermission == PERMISSION_GRANTED)
                    ) {
                        Text("Request network permissions")
                    }
                }
            }
        }
    }
}