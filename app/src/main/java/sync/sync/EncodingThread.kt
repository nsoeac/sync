package sync.sync

import android.media.MediaCodec
import android.media.MediaCodec.BUFFER_FLAG_CODEC_CONFIG
import android.util.Log

interface VideoHandler {
    fun handleConfig(buffer: ByteArray, start: Int, size: Int)
    fun handleVideo(buffer: ByteArray, start: Int, size: Int)
}

class EncodingThread(
    val encoder: MediaCodec,
    val outputHandler: VideoHandler
) : Thread() {
    companion object {
        const val TAG = "EncodingThread"
    }

    override fun run() {
        val bufferInfo = MediaCodec.BufferInfo()
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, -1)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {}
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> Log.w(TAG, "Format changed")
                outputBufferIndex >= 0 -> {
                    Log.d(TAG, "Got output buffer index $outputBufferIndex")

                    val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                    if (encodedData == null) {
                        Log.w(TAG, "Encoded data is null")
                    } else if (bufferInfo.size == 0){
                        Log.w(TAG, "Encoded data buffer is empty")
                    } else {
                        val isConfig = bufferInfo.flags.and(BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (isConfig) {
                            outputHandler.handleConfig(encodedData.array(), encodedData.position() + encodedData.arrayOffset(), encodedData.remaining())
                        } else {
                            outputHandler.handleVideo(encodedData.array(), encodedData.position() + encodedData.arrayOffset(), encodedData.remaining())
                        }
                    }

                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}