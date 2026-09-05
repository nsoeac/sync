package notsync.notsync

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
import notsync.notsync.ui.theme.NotSyncTheme

class Wrapper {
    companion object {
        private const val TAG = "Wrapper"
    }

    constructor(application: notsync.notsync.Application) {
        this.application = application
        pointer = init()
        callIntoManagedCode()
        stop()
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
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Text("Android", Modifier.padding(innerPadding))
                }
            }
        }
    }
}