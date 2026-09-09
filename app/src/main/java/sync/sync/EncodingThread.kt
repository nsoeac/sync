package sync.sync

import android.media.MediaCodec
import android.util.Log

class EncodingThread(val encoder: MediaCodec) : Thread() {
    companion object {
        const val TAG = "EncodingThread"
    }

    override fun run() {
        val bufferInfo = MediaCodec.BufferInfo()
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, 10_000)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {
                    Log.d(TAG, "Try again later")
                }
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                    Log.d(TAG, "Format changed")
                }
                outputBufferIndex >= 0 -> {
                    Log.d(TAG, "Got frame")
                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}