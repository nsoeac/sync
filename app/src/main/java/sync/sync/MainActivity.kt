package sync.sync

import android.app.Activity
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

class NativeWrapper(activity: Activity) {
    companion object {
        private const val TAG = "sync.NativeWrapper"
    }

    private var pointer: Long = init()
    private val assetManager = activity.assets

    external fun init(): Long

    external fun start()
    external fun stop()

    external fun callIntoManagedCode()

    fun managedCodeFunction() {
        Log.i(TAG, "Called into managedCodeFunction")
    }
}

class MainActivity : ComponentActivity() {
    companion object {
        init {
            System.loadLibrary("sync")
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        val nativeWrapper = NativeWrapper(this)
        nativeWrapper.init()
        nativeWrapper.callIntoManagedCode()
        nativeWrapper.stop()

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