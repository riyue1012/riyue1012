// =============================================================================
// firefly_layer.h —— 屏幕下方 1/3 萤火虫粒子特效
// -----------------------------------------------------------------------------
// 需求：
//   1. 横屏 480x320，仅在下方三分之一区域（y >= 213）显示黄色发光粒子；
//   2. 粒子模拟萤火虫：缓慢游荡飞行 + 明灭呼吸发光（带柔和光晕）；
//   3. 图层位于最上层（在 PetAvatar 之后创建，z-order 更高）；
//   4. 不影响触摸屏对桌宠的拖拽/缩放：
//        - 本层对象移除 CLICKABLE，不参与 LVGL 命中；
//        - PetAvatar 的 indev 直接读取 FT6X36 硬件，与 LVGL 对象树无关。
// 实现：
//   单个 lv_canvas（ARGB8888，带 alpha），定时器以固定步长更新粒子物理，
//   再把预渲染的径向光晕精灵以 source-over 方式叠加到画布。
// =============================================================================
#pragma once

#include <cstdint>
#include "esp_err.h"
#include "lvgl.h"

class Display;  // 前置声明，仅用于加锁/归属，避免头文件循环包含

class FireflyLayer {
public:
    explicit FireflyLayer(Display *display);
    ~FireflyLayer();

    /** @brief 创建画布、光晕精灵、粒子与动画定时器（调用方已持 LVGL 锁）*/
    esp_err_t Begin();

private:
    // ---- 常量（必须先于使用它们的成员数组声明）----
    static constexpr int CANVAS_W = 480;            // 画布宽（全屏宽）
    static constexpr int CANVAS_H = 107;            // 320/3 向上取整
    static constexpr int CANVAS_TOP = 213;          // 320 - 107，下方三分之一起点
    static constexpr int PARTICLE_COUNT = 20;       // 粒子数量
    static constexpr int GLOW_SIZE = 21;            // 光晕精灵边长（奇数，中心明确）
    static constexpr int GLOW_HALF = 10;            // 光晕中心下标
    static constexpr int TIMER_PERIOD_MS = 33;      // 约 30fps，足够萤火虫且省 CPU

    // ---- 单个萤火虫粒子（游荡模型 + 独立明灭相位）----
    struct Particle {
        float x;             // 画布坐标（像素）
        float y;
        float vx;            // 速度（像素/帧，固定步长）
        float vy;
        float glow_phase;    // 发光相位（随机初值，避免同步闪烁）
        float glow_speed;    // 发光角速度（每个粒子不同）
        float base_bright;   // 随机基础亮度上限（每只萤火虫不同，0.8~1.0）
    };

    // ---- 构建步骤 ----
    void BuildGlowSprite();   // 预渲染 21x21 径向光晕（ARGB8888）
    void CreateCanvas();      // 创建画布并在 PSRAM 分配缓冲
    void SpawnParticles();    // 随机初始化粒子
    void RenderFrame();       // 一帧：清屏 -> 物理 -> 叠加光晕 -> 失效重绘

    // ---- 绘制工具 ----
    // 以画布坐标 (dx,dy) 为光晕左上角，按 brightness(0..1) 做 source-over 混合
    void BlitGlow(int dx, int dy, float brightness);

    // ---- LVGL 定时器（在 lv_timer_handler 内执行，已持锁）----
    static void TimerCb(lv_timer_t *timer);

    // ---- 依赖 ----
    Display *display_;

    // ---- LVGL 对象 ----
    lv_obj_t *canvas_;
    lv_timer_t *timer_;

    // ---- 画布缓冲（PSRAM，手动分配/释放）----
    uint8_t *canvas_buf_;
    uint32_t canvas_stride_;
    uint32_t canvas_buf_size_;

    // ---- 光晕精灵（内部 RAM，ARGB8888，GLOW_SIZE*GLOW_SIZE*4）----
    uint8_t *glow_sprite_;

    // ---- 粒子数组（PARTICLE_COUNT 已在上方声明）----
    Particle particles_[PARTICLE_COUNT];
};
