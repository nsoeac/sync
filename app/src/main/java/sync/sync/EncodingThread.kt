package sync.sync

import android.media.MediaCodec
import android.media.MediaCodec.BUFFER_FLAG_CODEC_CONFIG
import android.media.MediaFormat.KEY_HEIGHT
import android.media.MediaFormat.KEY_WIDTH
import android.util.Log
import java.nio.ByteBuffer

interface VideoHandler {
    fun handleConfig(buffer: ByteBuffer, size: Int)
    fun handleVideo(buffer: ByteBuffer, size: Int)
}

class EncodingThread(
    val encoder: MediaCodec,
    val handler: VideoHandler
) : Thread() {
    companion object {
        const val TAG = "EncodingThread"
    }

    lateinit var buffer: ByteBuffer

    fun updateBuffer() {
        val width = encoder.outputFormat.getInteger(KEY_WIDTH)
        val height = encoder.outputFormat.getInteger(KEY_HEIGHT)
        val size = width * height
        if ((this::buffer.isInitialized) && (buffer.capacity() == size)) {
            Log.i(TAG, "Dimensions are $width * $height, but existing buffer can already store $size bytes")
        } else {
            Log.i(TAG, "Dimensions are $width * $height, so allocating a $size-byte buffer")
        }
        buffer = ByteBuffer.allocateDirect(size)
    }

    override fun run() {
        val bufferInfo = MediaCodec.BufferInfo()
        updateBuffer()
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, -1)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {}
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> updateBuffer()
                outputBufferIndex >= 0 -> {
                    Log.d(TAG, "Got output buffer index $outputBufferIndex")

                    val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                    if (encodedData == null) {
                        Log.w(TAG, "Encoded data is null")
                    } else if (bufferInfo.size == 0) {
                        Log.w(TAG, "Encoded data buffer is empty")
                    } else {
                        val size = encodedData.remaining()
                        assert(this::buffer.isInitialized)
                        assert(buffer.capacity() >= size)
                        ByteBuffer.wrap(buffer.array()).put(encodedData)

                        val isConfig = bufferInfo.flags.and(BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (isConfig) {
                            Log.d(TAG, "Handling config frame with $size bytes")
                            handler.handleConfig(buffer, size)
                        } else {
                            Log.d(TAG, "Handling video frame with $size bytes")
                            handler.handleVideo(buffer, size)
                        }
                    }

                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}