package sync.sync

import android.app.Activity
import android.content.res.AssetManager
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.tooling.preview.Preview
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
    val nativeWrapper = NativeWrapper(this)

    companion object {
        init {
            System.loadLibrary("sync")
        }
    }

    init {
        nativeWrapper.init()
        nativeWrapper.callIntoManagedCode()
        nativeWrapper.destroy()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            SyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Greeting(
                        name = "Android",
                        modifier = Modifier.padding(innerPadding)
                    )
                }
            }
        }
    }
}

@Composable
fun Greeting(name: String, modifier: Modifier = Modifier) {
    Text(
        text = "Hello $name!",
        modifier = modifier
    )
}

@Preview(showBackground = true)
@Composable
fun GreetingPreview() {
    SyncTheme {
        Greeting("Android")
    }
}