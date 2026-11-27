/**
 * @file audio_http_stream.cpp
 * @brief HTTP audio streaming implementation
 */

#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <stdint.h>
#include <atomic>
#include <new>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/ringbuf.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_heap_caps.h"   // MALLOC_CAP_SPIRAM：把流缓冲分配到 PSRAM

#include "audio_http_stream.h"
#include "audio_log.h"

#if CONFIG_AUDIO_PLAYER_ENABLE_HTTP_STREAM
#include "esp_http_client.h"
#ifdef ESP_PLATFORM
#include "esp_idf_version.h"
#endif
#endif

static const char *TAG = "audio_http_stream";

typedef struct audio_http_stream {
    audio_http_stream_config_t cfg;
    std::atomic<audio_http_stream_state_t> state;
    audio_http_stream_event_cb_t event_cb;
    void *event_cb_ctx;

    RingbufHandle_t ringbuf;
    SemaphoreHandle_t mutex;
    std::atomic<bool> task_running;
    std::atomic<bool> cancelled;
    std::atomic<bool> paused;
    std::atomic<bool> terminal;

    std::atomic<size_t> total_bytes_downloaded;
    std::atomic<int> content_length;

    audio_stream_io_handle_t io_handle;
    bool io_claimed;

    // Logical read position and the source position at the head of the ring.
    // A cursor behind the frontier is replaying the cached source prefix.
    size_t cursor;
    size_t frontier;

    // Seek support: keep an exact source prefix to allow bounded rewinding.
    uint8_t *initial_buf;
    size_t initial_buf_size;
    size_t initial_buf_filled;
} audio_http_stream_t;

/* ================= Stream I/O callbacks for HTTP stream ================= */

static size_t http_stream_buffered_bytes(const audio_http_stream_t *stream) {
    if (!stream || !stream->ringbuf) return 0;

    UBaseType_t items_waiting = 0;
    vRingbufferGetInfo(stream->ringbuf, NULL, NULL, NULL, NULL, &items_waiting);
    return static_cast<size_t>(items_waiting);
}

static size_t http_stream_read(void *ctx, void *buf, size_t size) {
    audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(ctx);
    if (!stream || !stream->ringbuf || (!buf && size != 0)) return 0;

    size_t total_read = 0;
    uint8_t *dst = static_cast<uint8_t*>(buf);

    // Replay only bytes explicitly sought behind the source frontier. Normal
    // sequential reads keep cursor == frontier and therefore never replay.
    while (total_read < size && !stream->cancelled && stream->cursor < stream->frontier) {
        if (!stream->initial_buf || stream->cursor >= stream->initial_buf_filled) {
            ESP_LOGE(TAG, "HTTP replay cursor is outside the cached prefix");
            return total_read;
        }

        size_t replay_end = stream->frontier;
        if (replay_end > stream->initial_buf_filled) {
            replay_end = stream->initial_buf_filled;
        }

        size_t to_copy = replay_end - stream->cursor;
        if (to_copy > size - total_read) {
            to_copy = size - total_read;
        }
        memcpy(dst + total_read, stream->initial_buf + stream->cursor, to_copy);
        total_read += to_copy;
        stream->cursor += to_copy;
    }

    // Once replay catches the frontier, continue with bytes from the ring.
    // If the producer (download task) is still running but temporarily has no
    // data (network jitter / TCP retransmit), keep waiting instead of giving up
    // after a fixed retry count. A short stall must NOT be reported as EOF,
    // otherwise the MP3 decoder marks the song finished and it stops early.
    while (total_read < size && !stream->cancelled) {
        const bool producer_terminal = stream->terminal;

        size_t item_size = 0;
        // Bound the time before the decoder can observe a stop request.
        void *item = xRingbufferReceiveUpTo(stream->ringbuf, &item_size,
                                              producer_terminal ? 0 : pdMS_TO_TICKS(50),
                                              size - total_read);

        if (item && item_size > 0) {
            if (item_size > SIZE_MAX - stream->frontier) {
                ESP_LOGE(TAG, "HTTP stream position overflow");
                vRingbufferReturnItem(stream->ringbuf, item);
                break;
            }

            memcpy(dst + total_read, item, item_size);

            // Keep an exact copy of the source prefix. The ring item must be
            // copied before it is returned to FreeRTOS.
            if (stream->initial_buf &&
                stream->initial_buf_filled == stream->frontier &&
                stream->initial_buf_filled < stream->initial_buf_size) {
                size_t to_save = item_size;
                if (to_save > stream->initial_buf_size - stream->initial_buf_filled) {
                    to_save = stream->initial_buf_size - stream->initial_buf_filled;
                }
                if (to_save > 0) {
                    memcpy(stream->initial_buf + stream->initial_buf_filled, item, to_save);
                    stream->initial_buf_filled += to_save;
                }
            }

            total_read += item_size;
            stream->frontier += item_size;
            stream->cursor = stream->frontier;
            // Rewinding is unsupported once the consumed prefix exceeds the cache.
            if (stream->initial_buf && stream->frontier > stream->initial_buf_size) {
                heap_caps_free(stream->initial_buf);
                stream->initial_buf = nullptr;
            }
            vRingbufferReturnItem(stream->ringbuf, item);
        } else if (item) {
            vRingbufferReturnItem(stream->ringbuf, item);
        } else if (producer_terminal) {
            // Producer finished/errored and the ring is empty: genuine end of data
            break;
        }
        // else: producer still active but ring temporarily empty -> loop and keep waiting
    }

    return total_read;
}

static int http_stream_seek(void *ctx, long offset, int whence) {
    audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(ctx);
    if (!stream) return -1;

    size_t target = 0;
    switch (whence) {
        case AUDIO_STREAM_SEEK_SET:
            if (offset < 0 ||
                static_cast<uintmax_t>(offset) > static_cast<uintmax_t>(SIZE_MAX)) {
                return -1;
            }
            target = static_cast<size_t>(offset);
            break;

        case AUDIO_STREAM_SEEK_CUR:
            if (offset < 0) {
                // Avoid negating LONG_MIN.
                const uintmax_t magnitude =
                    static_cast<uintmax_t>(-(offset + 1)) + UINTMAX_C(1);
                if (magnitude > static_cast<uintmax_t>(stream->cursor)) {
                    return -1;
                }
                target = stream->cursor - static_cast<size_t>(magnitude);
            } else {
                const uintmax_t increment = static_cast<uintmax_t>(offset);
                if (increment >
                    static_cast<uintmax_t>(SIZE_MAX - stream->cursor)) {
                    return -1;
                }
                target = stream->cursor + static_cast<size_t>(increment);
            }
            break;

        case AUDIO_STREAM_SEEK_END:
        default:
            return -1;
    }

    // A no-op remains valid even after the replay window has been exceeded.
    if (target == stream->cursor) {
        return 0;
    }

    // HTTP seek is limited to the fully cached consumed prefix. It never
    // blocks to consume unread network data, and failed seeks do not move.
    if (!stream->initial_buf ||
        stream->frontier > stream->initial_buf_filled ||
        target > stream->frontier) {
        return -1;
    }

    stream->cursor = target;
    return 0;
}

static long http_stream_tell(void *ctx) {
    const audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(ctx);
    if (!stream ||
        static_cast<uintmax_t>(stream->cursor) >
            static_cast<uintmax_t>(LONG_MAX)) {
        return -1;
    }
    return static_cast<long>(stream->cursor);
}

static int http_stream_eof(void *ctx) {
    audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(ctx);
    if (!stream) return 1;

    if (stream->cancelled) return 1;
    const bool replay_available = stream->cursor < stream->frontier;
    return stream->terminal &&
           !replay_available &&
           http_stream_buffered_bytes(stream) == 0;
}

static void http_stream_close(void *ctx) {
    (void)ctx;
}

static const audio_stream_io_ops_t http_stream_io_ops = {
    .read = http_stream_read,
    .seek = http_stream_seek,
    .tell = http_stream_tell,
    .eof = http_stream_eof,
    .close = http_stream_close
};

/* ================= Event dispatch ================= */

static void dispatch_event(audio_http_stream_t *stream, audio_http_stream_event_t event) {
    xSemaphoreTake(stream->mutex, portMAX_DELAY);
    const auto callback = stream->event_cb;
    void *ctx = stream->event_cb_ctx;
    xSemaphoreGive(stream->mutex);
    if (callback && !stream->cancelled) {
        callback(event, ctx);
    }
}

/* ================= HTTP download task ================= */

#if CONFIG_AUDIO_PLAYER_ENABLE_HTTP_STREAM

// ESP-IDF defines esp_http_client_event_cb_t with a mutable event pointer.
// cppcheck-suppress constParameterCallback
static esp_err_t http_event_handler(esp_http_client_event_t *evt) {
    switch (evt->event_id) {
        case HTTP_EVENT_ERROR:
            ESP_LOGE(TAG, "HTTP_EVENT_ERROR");
            break;
        case HTTP_EVENT_ON_CONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_CONNECTED");
            break;
        case HTTP_EVENT_HEADER_SENT:
            ESP_LOGI(TAG, "HTTP_EVENT_HEADER_SENT");
            break;
        case HTTP_EVENT_ON_HEADER:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key, evt->header_value);
            break;
#if defined(ESP_IDF_VERSION_MAJOR) && ESP_IDF_VERSION_MAJOR >= 6
        case HTTP_EVENT_ON_HEADERS_COMPLETE:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_HEADERS_COMPLETE");
            break;
        case HTTP_EVENT_ON_STATUS_CODE:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_STATUS_CODE, status=%d", esp_http_client_get_status_code(evt->client));
            break;
#endif
        case HTTP_EVENT_ON_DATA:
            ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
            break;
        case HTTP_EVENT_ON_FINISH:
            ESP_LOGI(TAG, "HTTP_EVENT_ON_FINISH");
            break;
        case HTTP_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "HTTP_EVENT_DISCONNECTED");
            break;
        case HTTP_EVENT_REDIRECT:
            ESP_LOGI(TAG, "HTTP_EVENT_REDIRECT");
            break;
        default:
            ESP_LOGW(TAG, "unhandled http event id: %d", evt->event_id);
            break;
    }
    return ESP_OK;
}

static bool wait_before_reconnect(audio_http_stream_t *stream, uint32_t &attempts) {
    if (!stream->cfg.enable_auto_reconnect || stream->total_bytes_downloaded != 0 ||
        (stream->cfg.max_reconnect_attempts && attempts >= stream->cfg.max_reconnect_attempts)) {
        return false;
    }
    ++attempts;
    const TickType_t start = xTaskGetTickCount();
    const TickType_t timeout = pdMS_TO_TICKS(stream->cfg.reconnect_timeout_ms);
    while (!stream->cancelled && (xTaskGetTickCount() - start) < timeout) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return !stream->cancelled;
}

static void http_download_task(void *arg) {
    audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(arg);
    esp_http_client_handle_t client = NULL;
    esp_err_t err;

    stream->state = AUDIO_HTTP_STREAM_STATE_CONNECTING;

    // Allocate download buffer once and reuse it in the loop (PSRAM, 2048 bytes)
    const int kDownloadBufSize = 2048;
    uint8_t *download_buf = static_cast<uint8_t*>(heap_caps_malloc(kDownloadBufSize, MALLOC_CAP_SPIRAM));
    uint32_t reconnect_attempts = 0;
    bool read_timed_out = false;
    if (!download_buf) {
        ESP_LOGE(TAG, "Failed to allocate download buffer");
        stream->state = AUDIO_HTTP_STREAM_STATE_ERROR;
        dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_ERROR);
        goto download_task_exit;
    }

    while (!stream->cancelled) {
        if (stream->paused) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (!client) {
            esp_http_client_config_t config = {};
            config.url = stream->cfg.url;
            config.event_handler = http_event_handler;
            config.timeout_ms = stream->cfg.read_timeout_ms;
            config.keep_alive_enable = false;
            config.skip_cert_common_name_check = true;

            client = esp_http_client_init(&config);
            if (!client) {
                ESP_LOGE(TAG, "Failed to initialize HTTP client");
                stream->state = AUDIO_HTTP_STREAM_STATE_ERROR;
                dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_ERROR);

                if (wait_before_reconnect(stream, reconnect_attempts)) continue;
                break;
            }

            err = esp_http_client_open(client, 0);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(err));
                esp_http_client_cleanup(client);
                client = NULL;
                stream->state = AUDIO_HTTP_STREAM_STATE_ERROR;
                dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_DISCONNECTED);

                if (wait_before_reconnect(stream, reconnect_attempts)) continue;
                break;
            }
            if (stream->cancelled) break;

            stream->state = AUDIO_HTTP_STREAM_STATE_BUFFERING;
            dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_CONNECTED);

            auto content_length = esp_http_client_fetch_headers(client);
            stream->content_length = content_length;
            if (stream->cancelled) break;
            read_timed_out = false;
        }

        // Reuse the download_buf allocated once before the loop
        uint8_t *buf = download_buf;

        int read_len = esp_http_client_read(client, reinterpret_cast<char*>(buf), kDownloadBufSize);

        if (stream->cancelled) break;

        if (read_len > 0) {
            read_timed_out = false;
            size_t written = 0;
            while (!stream->cancelled && written < static_cast<size_t>(read_len)) {
                size_t to_write = read_len - written;
                if (to_write > stream->cfg.buffer_size) to_write = stream->cfg.buffer_size;
                BaseType_t res = xRingbufferSend(stream->ringbuf, buf + written, to_write, pdMS_TO_TICKS(50));
                if (res == pdTRUE) {
                    written += to_write;
                }
            }
            stream->total_bytes_downloaded += written;

            const size_t bytes_available = http_stream_buffered_bytes(stream);

            LOGI_2("HTTP download: read=%d, total=%d, buffered=%d",
                    read_len, (int)stream->total_bytes_downloaded, (int)bytes_available);

            if (stream->state == AUDIO_HTTP_STREAM_STATE_BUFFERING &&
                bytes_available >= stream->cfg.high_watermark) {
                stream->state = AUDIO_HTTP_STREAM_STATE_PLAYING;
                dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_BUFFER_READY);
            }
        } else if (read_len == 0) {
            ESP_LOGI(TAG, "End of HTTP stream");
            stream->state = AUDIO_HTTP_STREAM_STATE_FINISHED;
            stream->terminal = true;
            dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_FINISHED);
            break;
        } else {
#ifdef ESP_ERR_HTTP_EAGAIN
            if (read_len == -ESP_ERR_HTTP_EAGAIN && !read_timed_out) {
                read_timed_out = true;
                continue;
            }
#endif
            ESP_LOGE(TAG, "HTTP read error: %d", read_len);
            esp_http_client_cleanup(client);
            client = NULL;
            stream->state = AUDIO_HTTP_STREAM_STATE_ERROR;
            dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_ERROR);

            // Reopening a URL starts at byte zero. Only retry before delivering data.
            if (wait_before_reconnect(stream, reconnect_attempts)) continue;
            break;
        }

        // download_buf is freed once after the loop, not here

        if (stream->state == AUDIO_HTTP_STREAM_STATE_PLAYING &&
            http_stream_buffered_bytes(stream) < stream->cfg.low_watermark) {
            stream->state = AUDIO_HTTP_STREAM_STATE_BUFFERING;
            dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_BUFFERING);
        }
    }

download_task_exit:
    stream->terminal = true;
    if (client) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    }

    // Free the reusable download buffer once at task end
    heap_caps_free(download_buf);

    stream->task_running = false;
    vTaskDelete(NULL);
}

#else

static void http_download_task(void *arg) {
    audio_http_stream_t *stream = static_cast<audio_http_stream_t*>(arg);
    ESP_LOGE(TAG, "HTTP streaming not enabled. Set CONFIG_AUDIO_PLAYER_ENABLE_HTTP_STREAM=y");
    stream->state = AUDIO_HTTP_STREAM_STATE_ERROR;
    stream->terminal = true;
    dispatch_event(stream, AUDIO_HTTP_STREAM_EVENT_ERROR);
    stream->task_running = false;
    vTaskDelete(NULL);
}

#endif

/* ================= Public API ================= */

audio_http_stream_handle_t audio_http_stream_open(const audio_http_stream_config_t *cfg) {
    ESP_RETURN_ON_FALSE(cfg != NULL, NULL, TAG, "cfg is NULL");
    ESP_RETURN_ON_FALSE(cfg->url != NULL, NULL, TAG, "url is NULL");

    auto *stream = new (std::nothrow) audio_http_stream_t{};
    ESP_RETURN_ON_FALSE(stream != NULL, NULL, TAG, "allocation failed");

    stream->content_length = -1;

    // Copy the URL string since caller may free it
    char *url_copy = strdup(cfg->url);
    if (!url_copy) {
        ESP_LOGE(TAG, "Failed to copy URL string");
        delete stream;
        return NULL;
    }

    stream->cfg = *cfg;
    stream->cfg.url = url_copy;

    if (stream->cfg.buffer_size == 0) {
        stream->cfg.buffer_size = 32 * 1024;
    }
    if (stream->cfg.low_watermark == 0) {
        stream->cfg.low_watermark = 8 * 1024;
    }
    if (stream->cfg.high_watermark == 0) {
        stream->cfg.high_watermark = 24 * 1024;
    }
    if (stream->cfg.low_watermark >= stream->cfg.high_watermark) {
        stream->cfg.low_watermark = stream->cfg.high_watermark / 2;
    }
    if (stream->cfg.task_stack_size == 0) {
        stream->cfg.task_stack_size = 4096;
    }
    if (stream->cfg.task_priority == 0) {
        stream->cfg.task_priority = tskIDLE_PRIORITY + 1;
    }

    // 把流缓冲分配到 PSRAM（8MB Octal），不占用稀缺的内部 SRAM。
    // 曾观察到内部堆最小仅剩约 16 字节，导致 lwIP 分配不到内存、下载停滞甚至崩溃。
    // 注意：WithCaps 创建的缓冲必须用 vRingbufferDeleteWithCaps 删除。
    stream->ringbuf = xRingbufferCreateWithCaps(stream->cfg.buffer_size,
                                                  RINGBUF_TYPE_BYTEBUF,
                                                  MALLOC_CAP_SPIRAM);
    if (!stream->ringbuf) {
        ESP_LOGE(TAG, "Failed to create ring buffer");
        free(url_copy);
        delete stream;
        return NULL;
    }

    stream->mutex = xSemaphoreCreateMutex();
    if (!stream->mutex) {
        ESP_LOGE(TAG, "Failed to create mutex");
        vRingbufferDeleteWithCaps(stream->ringbuf);
        free(url_copy);
        delete stream;
        return NULL;
    }

    stream->state = AUDIO_HTTP_STREAM_STATE_IDLE;
    stream->task_running = true;

    stream->io_handle = audio_stream_io_create(&http_stream_io_ops, stream);
    if (!stream->io_handle) {
        ESP_LOGE(TAG, "Failed to create stream I/O");
        vSemaphoreDelete(stream->mutex);
        vRingbufferDeleteWithCaps(stream->ringbuf);
        free(url_copy);
        delete stream;
        return NULL;
    }

    // Allocate initial buffer for seek support (8KB to cover MP3 headers)
    stream->initial_buf_size = 8 * 1024;
    stream->initial_buf = static_cast<uint8_t*>(heap_caps_malloc(stream->initial_buf_size, MALLOC_CAP_SPIRAM));
    if (!stream->initial_buf) {
        ESP_LOGW(TAG, "Failed to allocate initial buffer, seek will not be supported");
        stream->initial_buf_size = 0;
    }
    stream->initial_buf_filled = 0;

    BaseType_t res = xTaskCreatePinnedToCore(
        http_download_task,
        "audio_http",
        stream->cfg.task_stack_size,
        stream,
        stream->cfg.task_priority,
        nullptr,
        stream->cfg.task_core_id
    );

    if (res != pdPASS) {
        ESP_LOGE(TAG, "Failed to create download task");
        audio_stream_io_close(stream->io_handle);
        vSemaphoreDelete(stream->mutex);
        vRingbufferDeleteWithCaps(stream->ringbuf);
        heap_caps_free(stream->initial_buf);
        free(url_copy);
        delete stream;
        return NULL;
    }

    return stream;
}

esp_err_t audio_http_stream_get_io(audio_http_stream_handle_t h, audio_stream_io_handle_t *io_out) {
    ESP_RETURN_ON_FALSE(h != NULL, ESP_ERR_INVALID_ARG, TAG, "handle is NULL");
    ESP_RETURN_ON_FALSE(io_out != NULL, ESP_ERR_INVALID_ARG, TAG, "io_out is NULL");

    *io_out = h->io_handle;
    h->io_claimed = true;
    return ESP_OK;
}

esp_err_t audio_http_stream_register_cb(audio_http_stream_handle_t h,
                                          audio_http_stream_event_cb_t cb,
                                          void *user_ctx) {
    ESP_RETURN_ON_FALSE(h != NULL, ESP_ERR_INVALID_ARG, TAG, "handle is NULL");

    if (h->mutex) xSemaphoreTake(h->mutex, portMAX_DELAY);
    h->event_cb = cb;
    h->event_cb_ctx = user_ctx;
    if (h->mutex) xSemaphoreGive(h->mutex);

    return ESP_OK;
}

audio_http_stream_state_t audio_http_stream_get_state(audio_http_stream_handle_t h) {
    if (!h) return AUDIO_HTTP_STREAM_STATE_ERROR;
    return h->state;
}

size_t audio_http_stream_get_buffered_bytes(audio_http_stream_handle_t h) {
    return http_stream_buffered_bytes(h);
}

size_t audio_http_stream_get_total_bytes(audio_http_stream_handle_t h) {
    if (!h) return 0;
    return h->total_bytes_downloaded.load();
}

int audio_http_stream_get_content_length(audio_http_stream_handle_t h) {
    if (!h) return -1;
    return h->content_length.load();
}

esp_err_t audio_http_stream_pause(audio_http_stream_handle_t h) {
    ESP_RETURN_ON_FALSE(h != NULL, ESP_ERR_INVALID_ARG, TAG, "handle is NULL");

    h->paused = true;
    if (h->state == AUDIO_HTTP_STREAM_STATE_PLAYING ||
        h->state == AUDIO_HTTP_STREAM_STATE_BUFFERING) {
        h->state = AUDIO_HTTP_STREAM_STATE_PAUSED;
    }

    return ESP_OK;
}

esp_err_t audio_http_stream_resume(audio_http_stream_handle_t h) {
    ESP_RETURN_ON_FALSE(h != NULL, ESP_ERR_INVALID_ARG, TAG, "handle is NULL");

    h->paused = false;
    if (h->state == AUDIO_HTTP_STREAM_STATE_PAUSED) {
        h->state = AUDIO_HTTP_STREAM_STATE_BUFFERING;
    }

    return ESP_OK;
}

void audio_http_stream_cancel(audio_http_stream_handle_t h) {
    if (h) h->cancelled = true;
}

esp_err_t audio_http_stream_close(audio_http_stream_handle_t h) {
    if (!h) return ESP_OK;
    audio_http_stream_cancel(h);
    // The producer owns the HTTP client. It may still be inside a socket call.
    while (h->task_running) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (!h->io_claimed) {
        audio_stream_io_close(h->io_handle);
    }

    if (h->ringbuf) {
        vRingbufferDeleteWithCaps(h->ringbuf);
        h->ringbuf = NULL;
    }

    if (h->mutex) {
        vSemaphoreDelete(h->mutex);
        h->mutex = NULL;
    }

    if (h->initial_buf) {
        heap_caps_free(h->initial_buf);
        h->initial_buf = NULL;
    }

    if (h->cfg.url) {
        free(const_cast<char *>(h->cfg.url));
        h->cfg.url = NULL;
    }

    delete h;
    return ESP_OK;
}
