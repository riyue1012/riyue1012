// =============================================================================
// meteor_flare.h —— 背景最亮流星头部的十字星芒闪烁特效
// -----------------------------------------------------------------------------
// 需求：
//   1. 在背景左上方那颗最亮流星的头部（屏幕坐标约 85,116）叠加十字光芒
//      （水平 + 垂直两条柔和光线），并做“一闪一闪”的周期性明暗变化；
//   2. 使用独立的小尺寸透明画布（ARGB8888），仅覆盖流星头部周围，省内存；
//   3. 不影响触摸屏对桌宠的拖拽 / 缩放：
//        - 画布移除 CLICKABLE，不参与 LVGL 命中；
//        - PetAvatar 的 indev 直接读取触摸硬件，与 LVGL 对象树无关。
// =============================================================================
#pragma once

#include <cstdint>
#include "esp_err.h"
#include "lvgl.h"

class Display;  // 前置声明，仅表明归属，避免头文件循环包含

class MeteorFlare {
public:
    explicit MeteorFlare(Display *display);
    ~MeteorFlare();

    /** @brief 创建画布、星芒精灵与动画定时器（调用方已持 LVGL 锁）*/
    esp_err_t Begin();

private:
    // ---- 常量 ----
    static constexpr int FLARE_SIZE = 65;        // 画布 / 精灵边长（奇数，中心下标 32）
    static constexpr int HALF = 32;              // 中心下标
    static constexpr int METEOR_X = 85;          // 流星头部屏幕坐标（由源图定位换算得到）
    static constexpr int METEOR_Y = 116;
    static constexpr int TIMER_PERIOD_MS = 40;   // 25fps，闪烁平滑且省 CPU

    // ---- 构建步骤 ----
    void BuildFlareSprite();   // 预渲染 65x65 十字星芒（ARGB8888）
    void CreateCanvas();       // 在 PSRAM 分配画布并定位到流星头部
    void RenderFrame();        // 按当前闪烁亮度把精灵叠加到画布

    // ---- LVGL 定时器（在 lv_timer_handler 内执行，已持锁）----
    static void TimerCb(lv_timer_t *timer);

    // ---- 依赖 ----
    Display *display_;

    // ---- LVGL 对象 ----
    lv_obj_t *canvas_;
    lv_timer_t *timer_;

    // ---- 画布缓冲（PSRAM，手动分配 / 释放）----
    uint8_t *canvas_buf_;
    uint32_t canvas_stride_;
    uint32_t canvas_buf_size_;

    // ---- 星芒精灵（内部 RAM，ARGB8888，FLARE_SIZE*FLARE_SIZE*4）----
    uint8_t *flare_sprite_;

    // ---- 闪烁相位（随帧递增，驱动正弦明暗）----
    float phase_;
};
