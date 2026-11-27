// =============================================================================
// firefly_layer.cc —— 萤火虫粒子特效实现
// 包含：PSRAM 画布、径向光晕精灵、游荡粒子物理、source-over 发光混合
// 注意：所有 LVGL 调用均在持锁上下文（Begin 由调用方持锁；定时器在
//       lv_timer_handler 内运行，已持锁），故不再重复加锁。
// =============================================================================
#include "firefly_layer.h"

#include <cmath>
#include <cstring>
#include <esp_log.h>
#include "esp_heap_caps.h"
#include "esp_random.h"

static const char *TAG = "Firefly";

// -----------------------------------------------------------------------------
// 辅助：返回 [lo, hi) 内均匀分布的浮点随机数（基于硬件随机数，取低 24 位）
// -----------------------------------------------------------------------------
static inline float Frand(float lo, float hi)
{
    float u = (float)(esp_random() & 0x00FFFFFF) / (float)0x01000000;
    return lo + (hi - lo) * u;
}

// -----------------------------------------------------------------------------
// 构造 / 析构
// -----------------------------------------------------------------------------
FireflyLayer::FireflyLayer(Display *display)
    : display_(display),
      canvas_(nullptr),
      timer_(nullptr),
      canvas_buf_(nullptr),
      canvas_stride_(0),
      canvas_buf_size_(0),
      glow_sprite_(nullptr)
{
    // 粒子数组为固定成员，无需动态分配；这里清零防止未初始化
    memset(particles_, 0, sizeof(particles_));
}

FireflyLayer::~FireflyLayer()
{
    // 先停定时器，防止回调在资源释放后继续访问
    if (timer_ != nullptr) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    // 删除画布（canvas 析构仅丢弃图像缓存，不会释放外部 buffer）
    if (canvas_ != nullptr) {
        lv_obj_delete(canvas_);
        canvas_ = nullptr;
    }
    // 释放手动分配的 PSRAM 画布与内部 RAM 光晕精灵
    if (canvas_buf_ != nullptr) {
        heap_caps_free(canvas_buf_);
        canvas_buf_ = nullptr;
    }
    if (glow_sprite_ != nullptr) {
        heap_caps_free(glow_sprite_);
        glow_sprite_ = nullptr;
    }
}

// -----------------------------------------------------------------------------
// Begin：按顺序构建光晕、画布、粒子，并启动定时器
// -----------------------------------------------------------------------------
esp_err_t FireflyLayer::Begin()
{
    BuildGlowSprite();
    if (glow_sprite_ == nullptr) {
        ESP_LOGE(TAG, "build glow sprite failed");
        return ESP_ERR_NO_MEM;
    }

    CreateCanvas();
    if (canvas_ == nullptr || canvas_buf_ == nullptr) {
        ESP_LOGE(TAG, "create canvas failed");
        return ESP_ERR_NO_MEM;
    }

    SpawnParticles();

    // 创建 LVGL 定时器，user_data 指向本实例
    timer_ = lv_timer_create(TimerCb, TIMER_PERIOD_MS, this);
    if (timer_ == nullptr) {
        ESP_LOGE(TAG, "create timer failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "firefly layer started (%d particles, %dx%d at y=%d)",
             PARTICLE_COUNT, CANVAS_W, CANVAS_H, CANVAS_TOP);
    return ESP_OK;
}

// -----------------------------------------------------------------------------
// BuildGlowSprite：预渲染一个 GLOW_SIZE x GLOW_SIZE 的径向光晕（ARGB8888）
// 中心暖白、外围金黄，alpha 按 (1-r)^2 二次衰减，边缘柔和
// ARGB8888 内存字节序：[0]=B [1]=G [2]=R [3]=A
// -----------------------------------------------------------------------------
void FireflyLayer::BuildGlowSprite()
{
    const size_t bytes = GLOW_SIZE * GLOW_SIZE * 4;
    glow_sprite_ = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (glow_sprite_ == nullptr) {
        return;
    }
    memset(glow_sprite_, 0, bytes);

    for (int j = 0; j < GLOW_SIZE; ++j) {
        for (int i = 0; i < GLOW_SIZE; ++i) {
            float dx = (float)(i - GLOW_HALF);
            float dy = (float)(j - GLOW_HALF);
            float d = sqrtf(dx * dx + dy * dy);
            float r = d / (float)GLOW_HALF;   // 0 中心 .. 1 边缘

            uint8_t *p = glow_sprite_ + ((j * GLOW_SIZE + i) * 4);
            if (r >= 1.0f) {
                // 半径外完全透明
                p[0] = p[1] = p[2] = p[3] = 0;
                continue;
            }

            float fall = 1.0f - r;
            float a = 255.0f * fall * fall;            // 二次 alpha 衰减
            float t = r;                              // 0 中心 -> 1 边缘
            // 中心暖白 (255,250,210) -> 外围金黄 (255,170,40)
            float rr = 255.0f;
            float gg = 250.0f + (170.0f - 250.0f) * t;
            float bb = 210.0f + (40.0f - 210.0f) * t;

            p[0] = (uint8_t)lroundf(bb);
            p[1] = (uint8_t)lroundf(gg);
            p[2] = (uint8_t)lroundf(rr);
            p[3] = (uint8_t)lroundf(a);
        }
    }
}

// -----------------------------------------------------------------------------
// CreateCanvas：在 PSRAM 分配画布缓冲，创建 canvas 并定位到屏幕下方三分之一
// -----------------------------------------------------------------------------
void FireflyLayer::CreateCanvas()
{
    // 由 LVGL 计算对齐后的行跨度（ARGB8888，每像素 4 字节）
    canvas_stride_ = lv_draw_buf_width_to_stride(CANVAS_W, LV_COLOR_FORMAT_ARGB8888);
    canvas_buf_size_ = canvas_stride_ * CANVAS_H;

    canvas_buf_ = (uint8_t *)heap_caps_malloc(
        canvas_buf_size_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (canvas_buf_ == nullptr) {
        ESP_LOGE(TAG, "canvas PSRAM alloc failed (%u bytes)",
                 (unsigned)canvas_buf_size_);
        return;
    }
    memset(canvas_buf_, 0, canvas_buf_size_);   // 初始全透明

    // 画布挂在当前活动屏幕，且在 PetAvatar 之后创建 -> 位于最上层
    canvas_ = lv_canvas_create(lv_screen_active());
    lv_canvas_set_buffer(canvas_, canvas_buf_, CANVAS_W, CANVAS_H,
                         LV_COLOR_FORMAT_ARGB8888);
    lv_obj_set_pos(canvas_, 0, CANVAS_TOP);

    // 关键：移除可点击/可滚动，使其不参与任何 LVGL 命中与滚动
    lv_obj_remove_flag(canvas_,
        (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_scrollbar_mode(canvas_, LV_SCROLLBAR_MODE_OFF);
    // 去掉可能的边框/内边距，避免出现矩形轮廓
    lv_obj_set_style_border_width(canvas_, 0, 0);
    lv_obj_set_style_pad_all(canvas_, 0, 0);
}

// -----------------------------------------------------------------------------
// SpawnParticles：随机初始化粒子的位置、速度方向与发光相位
// -----------------------------------------------------------------------------
void FireflyLayer::SpawnParticles()
{
    for (int k = 0; k < PARTICLE_COUNT; ++k) {
        Particle &p = particles_[k];
        p.x = Frand(15.0f, (float)(CANVAS_W - 15));
        p.y = Frand(8.0f, (float)(CANVAS_H - 8));

        float angle = Frand(0.0f, 2.0f * (float)M_PI);
        float speed = Frand(0.3f, 0.8f);
        p.vx = cosf(angle) * speed;
        p.vy = sinf(angle) * speed;

        p.glow_phase = Frand(0.0f, 2.0f * (float)M_PI);
        p.glow_speed = Frand(0.04f, 0.10f);

        // 每只萤火虫随机基础亮度上限，形成明暗差异
        p.base_bright = Frand(0.80f, 1.0f);
    }
}

// -----------------------------------------------------------------------------
// TimerCb：LVGL 定时器静态回调，转发给实例
// -----------------------------------------------------------------------------
void FireflyLayer::TimerCb(lv_timer_t *timer)
{
    FireflyLayer *self = static_cast<FireflyLayer *>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->RenderFrame();
    }
}

// -----------------------------------------------------------------------------
// RenderFrame：一帧完整流程（固定步长，不依赖真实时间，稳定可复现）
// -----------------------------------------------------------------------------
void FireflyLayer::RenderFrame()
{
    // 1. 清空画布为全透明
    memset(canvas_buf_, 0, canvas_buf_size_);

    constexpr float WANDER = 0.15f;     // 每帧随机扰动幅度
    constexpr float MAX_SPEED = 0.9f;   // 速度上限（像素/帧）
    constexpr float MIN_SPEED = 0.25f;  // 速度下限，保证持续飞行
    constexpr float MARGIN = 6.0f;      // 粒子中心到画布边缘的安全距离

    for (int k = 0; k < PARTICLE_COUNT; ++k) {
        Particle &p = particles_[k];

        // 2. 游荡：速度加随机扰动
        p.vx += Frand(-WANDER, WANDER);
        p.vy += Frand(-WANDER, WANDER);

        float sp = sqrtf(p.vx * p.vx + p.vy * p.vy);
        if (sp < 0.0001f) {
            // 几乎静止时给一个随机方向
            float a = Frand(0.0f, 2.0f * (float)M_PI);
            p.vx = cosf(a) * MIN_SPEED;
            p.vy = sinf(a) * MIN_SPEED;
        } else if (sp > MAX_SPEED) {
            // 限速
            p.vx *= MAX_SPEED / sp;
            p.vy *= MAX_SPEED / sp;
        } else if (sp < MIN_SPEED) {
            // 提速到下限，保持运动
            p.vx *= MIN_SPEED / sp;
            p.vy *= MIN_SPEED / sp;
        }

        // 3. 位置积分 + 边界反弹
        p.x += p.vx;
        p.y += p.vy;
        if (p.x < MARGIN) { p.x = MARGIN; if (p.vx < 0) p.vx = -p.vx; }
        if (p.x > CANVAS_W - MARGIN) { p.x = CANVAS_W - MARGIN; if (p.vx > 0) p.vx = -p.vx; }
        if (p.y < MARGIN) { p.y = MARGIN; if (p.vy < 0) p.vy = -p.vy; }
        if (p.y > CANVAS_H - MARGIN) { p.y = CANVAS_H - MARGIN; if (p.vy > 0) p.vy = -p.vy; }

        // 4. 明灭呼吸：正弦后平方，暗的时间长、亮起来短促，更像萤火虫
        p.glow_phase += p.glow_speed;
        float s = 0.5f + 0.5f * sinf(p.glow_phase);
        // 提高暗部底限让整体更亮（0.45~1.0），再乘每只随机基础亮度
        float pulse = 0.45f + 0.55f * s * s;
        float brightness = p.base_bright * pulse;
        if (brightness > 1.0f) brightness = 1.0f;

        // 5. 以粒子中心对齐光晕中心进行叠加
        BlitGlow((int)lroundf(p.x) - GLOW_HALF,
                 (int)lroundf(p.y) - GLOW_HALF,
                 brightness);
    }

    // 6. 通知 LVGL 画布内容已变化，触发重绘
    lv_obj_invalidate(canvas_);
}

// -----------------------------------------------------------------------------
// BlitGlow：把光晕精灵以 source-over 规则混合到画布
//   dx,dy        精灵左上角在画布中的坐标
//   brightness   整体亮度系数（0..1），乘到源 alpha 上
// -----------------------------------------------------------------------------
void FireflyLayer::BlitGlow(int dx, int dy, float brightness)
{
    for (int j = 0; j < GLOW_SIZE; ++j) {
        int ty = dy + j;
        if (ty < 0 || ty >= CANVAS_H) continue;
        for (int i = 0; i < GLOW_SIZE; ++i) {
            int tx = dx + i;
            if (tx < 0 || tx >= CANVAS_W) continue;

            const uint8_t *sp = glow_sprite_ + ((j * GLOW_SIZE + i) * 4);
            if (sp[3] == 0) continue;                 // 完全透明像素跳过

            float sa_f = (sp[3] / 255.0f) * brightness;
            if (sa_f <= 0.0f) continue;

            uint8_t *dp = canvas_buf_ + (ty * canvas_stride_) + tx * 4;
            float da_f = dp[3] / 255.0f;
            float out_a = sa_f + da_f * (1.0f - sa_f);
            if (out_a < (1.0f / 255.0f)) {
                dp[0] = dp[1] = dp[2] = dp[3] = 0;
                continue;
            }

            // 对 B,G,R 三通道做 source-over
            for (int c = 0; c < 3; ++c) {
                float v = (sp[c] * sa_f + dp[c] * da_f * (1.0f - sa_f)) / out_a;
                if (v < 0.0f) v = 0.0f;
                if (v > 255.0f) v = 255.0f;
                dp[c] = (uint8_t)lroundf(v);
            }
            dp[3] = (uint8_t)lroundf(out_a * 255.0f);
        }
    }
}
