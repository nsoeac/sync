package sync.sync

import android.app.Application
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.ui.Modifier
import sync.sync.ui.theme.SyncTheme

class NativeWrapper {
    companion object {
        private const val TAG = "sync.NativeWrapper"
    }

    constructor(application: Application) {
        this.application = application
        pointer = init()
    }

    private val pointer: Long
    private val application: Application

    private external fun init(): Long

    external fun start()
    external fun stop()

    external fun callIntoManagedCode()

    fun managedCodeFunction() {
        Log.i(TAG, "Called into managedCodeFunction")
    }
}

class SyncApplication : Application() {
    companion object {
        private const val TAG = "sync.SyncApplication"
        init {
            Log.i(TAG, "Application started")
            System.loadLibrary("sync")
        }
    }

    override fun onCreate() {
        super.onCreate()
        val nativeWrapper = NativeWrapper(this)
        nativeWrapper.callIntoManagedCode()
        nativeWrapper.stop()
    }
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            SyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Text("Android", Modifier.padding(innerPadding))
                }
            }
        }
    }
}