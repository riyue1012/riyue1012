// =============================================================================
// meteor_flare.cc —— 流星十字星芒特效实现
// 包含：PSRAM 透明画布、十字星芒精灵（高斯臂 + 中心亮核）、正弦闪烁混合
// 注意：所有 LVGL 调用均在持锁上下文（Begin 由调用方持锁；定时器在
//       lv_timer_handler 内运行，已持锁），故不再重复加锁。
// =============================================================================
#include "meteor_flare.h"

#include <cmath>
#include <cstring>
#include <esp_log.h>
#include "esp_heap_caps.h"

static const char *TAG = "MeteorFlare";

// -----------------------------------------------------------------------------
// 构造 / 析构
// -----------------------------------------------------------------------------
MeteorFlare::MeteorFlare(Display *display)
    : display_(display),
      canvas_(nullptr),
      timer_(nullptr),
      canvas_buf_(nullptr),
      canvas_stride_(0),
      canvas_buf_size_(0),
      flare_sprite_(nullptr),
      phase_(0.0f)
{
}

MeteorFlare::~MeteorFlare()
{
    // 先停定时器，防止回调在资源释放后继续访问
    if (timer_ != nullptr) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    // 删除画布（canvas 析构仅丢弃图像缓存，不释放外部 buffer）
    if (canvas_ != nullptr) {
        lv_obj_delete(canvas_);
        canvas_ = nullptr;
    }
    // 释放手动分配的 PSRAM 画布与内部 RAM 星芒精灵
    if (canvas_buf_ != nullptr) {
        heap_caps_free(canvas_buf_);
        canvas_buf_ = nullptr;
    }
    if (flare_sprite_ != nullptr) {
        heap_caps_free(flare_sprite_);
        flare_sprite_ = nullptr;
    }
}

// -----------------------------------------------------------------------------
// BuildFlareSprite：预渲染 65x65 十字星芒（水平 + 垂直高斯臂 + 中心亮核）
// ARGB8888 内存字节序：[0]=B [1]=G [2]=R [3]=A
// -----------------------------------------------------------------------------
void MeteorFlare::BuildFlareSprite()
{
    const size_t bytes = FLARE_SIZE * FLARE_SIZE * 4;
    flare_sprite_ = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (flare_sprite_ == nullptr) {
        return;
    }
    memset(flare_sprite_, 0, bytes);

    const float sigma = 1.85f;                 // 光线粗细（高斯标准差）
    const float two_sigma2 = 2.0f * sigma * sigma;
    const float core_radius = 13.0f;            // 中心亮核半径

    for (int j = 0; j < FLARE_SIZE; ++j) {
        for (int i = 0; i < FLARE_SIZE; ++i) {
            float dx = (float)(i - HALF);
            float dy = (float)(j - HALF);

            // 水平臂：沿 x 方向做幂次长度衰减，y 方向用高斯控制光线粗细
            float rx = fabsf(dx) / (float)HALF;
            float arm_h = (rx < 1.0f)
                ? powf(1.0f - rx, 1.1f) * expf(-(dy * dy) / two_sigma2)
                : 0.0f;
            // 垂直臂：沿 y 方向衰减，x 方向高斯
            float ry = fabsf(dy) / (float)HALF;
            float arm_v = (ry < 1.0f)
                ? powf(1.0f - ry, 1.1f) * expf(-(dx * dx) / two_sigma2)
                : 0.0f;
            // 中心亮核：径向二次衰减，增强流星头部
            float d = sqrtf(dx * dx + dy * dy);
            float core = (d < core_radius)
                ? powf(1.0f - d / core_radius, 2.0f)
                : 0.0f;

            float intensity = arm_h + arm_v + core * 1.0f;
            if (intensity > 1.0f) intensity = 1.0f;

            uint8_t *p = flare_sprite_ + ((j * FLARE_SIZE + i) * 4);
            p[0] = 255;   // B（纯白，更耀眼）
            p[1] = 255;   // G
            p[2] = 255;   // R
            p[3] = (uint8_t)lroundf(255.0f * intensity);
        }
    }
}

// -----------------------------------------------------------------------------
// CreateCanvas：在 PSRAM 分配画布缓冲，创建 canvas 并让其中心对齐流星头部
// -----------------------------------------------------------------------------
void MeteorFlare::CreateCanvas()
{
    // LVGL 计算对齐后的行跨度（ARGB8888，每像素 4 字节）
    canvas_stride_ = lv_draw_buf_width_to_stride(FLARE_SIZE, LV_COLOR_FORMAT_ARGB8888);
    canvas_buf_size_ = canvas_stride_ * FLARE_SIZE;

    canvas_buf_ = (uint8_t *)heap_caps_malloc(
        canvas_buf_size_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (canvas_buf_ == nullptr) {
        ESP_LOGE(TAG, "canvas PSRAM alloc failed (%u bytes)", (unsigned)canvas_buf_size_);
        return;
    }
    memset(canvas_buf_, 0, canvas_buf_size_);   // 初始全透明

    // 画布挂在活动屏幕
    canvas_ = lv_canvas_create(lv_screen_active());
    lv_canvas_set_buffer(canvas_, canvas_buf_, FLARE_SIZE, FLARE_SIZE,
                         LV_COLOR_FORMAT_ARGB8888);
    // 精灵中心(HALF)对齐流星头部，故左上角 = 流星坐标 - HALF
    lv_obj_set_pos(canvas_, METEOR_X - HALF, METEOR_Y - HALF);

    // 移除可点击 / 可滚动，使其不参与任何 LVGL 命中与滚动
    lv_obj_remove_flag(canvas_,
        (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_scrollbar_mode(canvas_, LV_SCROLLBAR_MODE_OFF);
    // 去掉边框 / 内边距，避免出现矩形轮廓
    lv_obj_set_style_border_width(canvas_, 0, 0);
    lv_obj_set_style_pad_all(canvas_, 0, 0);
}

// -----------------------------------------------------------------------------
// RenderFrame：清屏 -> 计算当前闪烁亮度 -> 把星芒精灵叠加到透明画布
// -----------------------------------------------------------------------------
void MeteorFlare::RenderFrame()
{
    // 1. 清空画布为全透明
    memset(canvas_buf_, 0, canvas_buf_size_);

    // 2. 闪烁亮度：相位递增，正弦映射到 0.4~1.0（保留底限，不会完全消失）
    phase_ += 0.25f;
    float wave = 0.5f + 0.5f * sinf(phase_);
    float brightness = 0.65f + 0.35f * wave;

    // 3. 逐像素叠加。目标画布全透明，source-over 结果即源颜色 + 缩放后的 alpha
    for (int j = 0; j < FLARE_SIZE; ++j) {
        for (int i = 0; i < FLARE_SIZE; ++i) {
            const uint8_t *sp = flare_sprite_ + ((j * FLARE_SIZE + i) * 4);
            if (sp[3] == 0) continue;          // 完全透明像素跳过

            uint8_t *dp = canvas_buf_ + j * canvas_stride_ + i * 4;
            float src_a = (sp[3] / 255.0f) * brightness;
            dp[0] = sp[0];                     // 颜色保持源值（dst 透明）
            dp[1] = sp[1];
            dp[2] = sp[2];
            dp[3] = (uint8_t)lroundf(src_a * 255.0f);
        }
    }

    // 4. 通知画布内容已变化，触发重绘
    lv_obj_invalidate(canvas_);
}

// -----------------------------------------------------------------------------
// TimerCb：LVGL 定时器静态回调，转发给实例
// -----------------------------------------------------------------------------
void MeteorFlare::TimerCb(lv_timer_t *timer)
{
    MeteorFlare *self = static_cast<MeteorFlare *>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->RenderFrame();
    }
}

// -----------------------------------------------------------------------------
// Begin：构建星芒、画布，并启动闪烁定时器
// -----------------------------------------------------------------------------
esp_err_t MeteorFlare::Begin()
{
    BuildFlareSprite();
    if (flare_sprite_ == nullptr) {
        ESP_LOGE(TAG, "build flare sprite failed");
        return ESP_ERR_NO_MEM;
    }

    CreateCanvas();
    if (canvas_ == nullptr || canvas_buf_ == nullptr) {
        ESP_LOGE(TAG, "create canvas failed");
        return ESP_ERR_NO_MEM;
    }

    phase_ = 0.0f;
    timer_ = lv_timer_create(TimerCb, TIMER_PERIOD_MS, this);
    if (timer_ == nullptr) {
        ESP_LOGE(TAG, "create timer failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "meteor flare started at (%d,%d)", METEOR_X, METEOR_Y);
    return ESP_OK;
}
