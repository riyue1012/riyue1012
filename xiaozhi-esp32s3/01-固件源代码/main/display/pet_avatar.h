// =============================================================================
// pet_avatar.h —— Cyrene 桌宠移植到小智（方案 A：离线立绘 + 情绪 + 触摸 + 气泡）
// -----------------------------------------------------------------------------
// 职责：
//   1. 从 assets 分区（内存映射）加载 18 张透明立绘，替换原 emoji 文本表情；
//   2. 全屏透明图层上显示桌宠，支持单指拖拽、双指捏合缩放；
//   3. 情绪切换时播放“蹦一下”弹跳（无待机呼吸/浮动）；
//   4. 对话文字以气泡形式显示在桌宠头顶，并随桌宠移动。
// =============================================================================
#pragma once

#include <cstdint>
#include <cstring>
#include "esp_err.h"
#include "esp_lcd_touch.h"   // 触摸控制器句柄类型
#include "esp_mmap_assets.h" // 内存映射资产 API
#include "lvgl.h"            // LVGL 9.3

class Display;  // 前置声明，仅用于加锁，避免头文件循环包含

class PetAvatar {
public:
    PetAvatar(Display *display, esp_lcd_touch_handle_t touch);
    ~PetAvatar();

    esp_err_t Begin();
    void SetEmotion(const char *emotion);

    /** @brief 触摸输入设备读回调（由静态 indev 函数转发，需 public）*/
    void ReadTouch(lv_indev_data_t *data);

    /**
     * @brief 设置/更新跟随桌宠的对话气泡
     * @param role 消息角色："user" / "assistant" / "system"
     * @param content 文本内容；空串或 nullptr 时隐藏气泡
     */
    void SetBubbleText(const char *role, const char *content);

private:
    // ---- 初始化分步 ----
    esp_err_t OpenAssets();
    void CreateOverlay();
    void RegisterTouchIndev();
    void CreateBubble();

    // ---- 动画（仅情绪切换弹跳）----
    void PlayPop();
    void RefreshVisual();   // 合成位置/缩放并应用到 image
    void UpdateBubble();    // 根据桌宠当前位置重新定位气泡

    // ---- 几何/工具 ----
    int FindIndex(const char *base_name);
    bool HitTestPet(int x, int y);
    void ClampPosition();
    const char *ResolveFile(const char *emotion);

    // ---- LVGL 动画执行回调（静态，转发到实例）----
    static void PopExecCb(void *var, int32_t v);
    static void FadeExecCb(void *var, int32_t v);

    // ---- 依赖 ----
    Display *display_;
    esp_lcd_touch_handle_t touch_;

    // ---- 内存映射资产 ----
    mmap_assets_handle_t assets_;
    int file_count_;
    lv_img_dsc_t dsc_[20];

    // ---- LVGL 对象 ----
    lv_obj_t *overlay_;        // 全屏透明容器
    lv_obj_t *image_;          // 桌宠图片
    lv_obj_t *bubble_;         // 对话气泡容器
    lv_obj_t *bubble_label_;   // 气泡内文本
    int current_index_;

    // ---- 几何状态（用户控制）----
    float scale_;              // 捏合缩放（0.6~1.4）
    int pos_x_;                // 逻辑框左上角
    int pos_y_;

    // ---- 情绪切换弹跳倍率（默认 1.0）----
    float pop_;

    // ---- 触摸状态机 ----
    enum Mode {
        MODE_IDLE = 0,
        MODE_DRAG,
        MODE_PASS,
        MODE_PINCH
    };
    Mode mode_;
    int last_x_, last_y_;
    float last_pinch_dist_;
    int last_mid_x_, last_mid_y_;
    lv_indev_t *indev_;

    // ---- 常量 ----
    static constexpr int SRC_W = 300;
    static constexpr int SRC_H = 280;
    static constexpr float SCALE_MIN = 0.6f;
    static constexpr float SCALE_MAX = 1.4f;
    static constexpr int SCREEN_W = 480;
    static constexpr int SCREEN_H = 320;
    static constexpr int BUBBLE_MAX_W = 260;
};
