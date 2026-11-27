// =============================================================================
// pet_avatar.cc —— Cyrene 桌宠移植到小智（方案 A）实现
// 包含：内存映射立绘加载、触摸拖拽/缩放、情绪切换弹跳、跟随气泡
// 注意：无待机呼吸/浮动；触摸必须先 read_data 再 get_coordinates
// =============================================================================
#include "pet_avatar.h"

#include <cmath>
#include "display.h"  // DisplayLockGuard（Display 的友元，负责加/解锁）

static const char *TAG = "PetAvatar";

// -----------------------------------------------------------------------------
// LVGL 输入设备静态读回调：LVGL 要求 C 风格函数，这里转发给实例
// -----------------------------------------------------------------------------
static void IndevReadCallback(lv_indev_t *indev, lv_indev_data_t *data)
{
    PetAvatar *self = static_cast<PetAvatar *>(lv_indev_get_driver_data(indev));
    if (self != nullptr) {
        self->ReadTouch(data);
    }
}

// -----------------------------------------------------------------------------
// LVGL 动画静态执行回调（LVGL 在自身任务中调用，已持锁）
// -----------------------------------------------------------------------------
void PetAvatar::PopExecCb(void *var, int32_t v)
{
    PetAvatar *self = static_cast<PetAvatar *>(var);
    self->pop_ = v / 100.0f;      // 100..112 → 1.0..1.12
    self->RefreshVisual();
}

void PetAvatar::FadeExecCb(void *var, int32_t v)
{
    PetAvatar *self = static_cast<PetAvatar *>(var);
    lv_obj_set_style_opa(self->bubble_, v, 0);
}

// -----------------------------------------------------------------------------
// 构造 / 析构
// -----------------------------------------------------------------------------
PetAvatar::PetAvatar(Display *display, esp_lcd_touch_handle_t touch)
    : display_(display),
      touch_(touch),
      assets_(nullptr),
      file_count_(0),
      overlay_(nullptr),
      image_(nullptr),
      bubble_(nullptr),
      bubble_label_(nullptr),
      current_index_(0),
      scale_(0.9f),
      pos_x_(90),
      pos_y_(0),
      pop_(1.0f),
      mode_(MODE_IDLE),
      last_x_(0),
      last_y_(0),
      last_pinch_dist_(1.0f),
      last_mid_x_(0),
      last_mid_y_(0),
      indev_(nullptr)
{
    memset(dsc_, 0, sizeof(dsc_));
}

PetAvatar::~PetAvatar()
{
    if (lv_is_initialized()) {
        lv_anim_delete(this, PopExecCb);
        lv_anim_delete(this, FadeExecCb);
    }
    if (indev_ != nullptr) {
        lv_indev_delete(indev_);
        indev_ = nullptr;
    }
    if (overlay_) lv_obj_delete(overlay_);
    if (assets_ != nullptr) {
        mmap_assets_del(assets_);
        assets_ = nullptr;
    }
}

// -----------------------------------------------------------------------------
// Begin：完整初始化（由 LcdDisplay::InitializePet 调用，调用方已持锁）
// -----------------------------------------------------------------------------
esp_err_t PetAvatar::Begin()
{
    esp_err_t ret = OpenAssets();
    if (ret != ESP_OK) {
        return ret;
    }

    // 以下均为 LVGL 操作；DisplayLockGuard 是 Display 的友元，自动加/解锁
    DisplayLockGuard lock(display_);
    CreateOverlay();
    CreateBubble();
    RegisterTouchIndev();
    return ESP_OK;
}

// -----------------------------------------------------------------------------
// OpenAssets：打开 assets 分区，把每个文件包装成 lv_img_dsc_t
// -----------------------------------------------------------------------------
esp_err_t PetAvatar::OpenAssets()
{
    mmap_assets_config_t cfg = {};
    cfg.partition_label = "assets";   // 与分区表 label 一致
    cfg.max_files = 20;               // 描述符上限
    cfg.flags.mmap_enable = 1;        // 启用 flash 内存映射

    esp_err_t ret = mmap_assets_new(&cfg, &assets_);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "mmap_assets_new failed: %s", esp_err_to_name(ret));
        return ret;
    }

    file_count_ = mmap_assets_get_stored_files(assets_);
    const int capacity = sizeof(dsc_) / sizeof(dsc_[0]);
    if (file_count_ > capacity) file_count_ = capacity;
    if (file_count_ <= 0) return ESP_ERR_NOT_FOUND;
    ESP_LOGI(TAG, "stored pet files: %d", file_count_);

    for (int i = 0; i < file_count_ && i < 20; ++i) {
        const uint8_t *bin = mmap_assets_get_mem(assets_, i);
        int bin_size = mmap_assets_get_size(assets_, i);
        if (bin == nullptr || bin_size <= (int)sizeof(lv_image_header_t)) {
            continue;
        }

        lv_img_dsc_t &dsc = dsc_[i];
        memset(&dsc, 0, sizeof(lv_img_dsc_t));
        // BIN 前 12 字节是 lv_image_header_t，像素数据紧跟其后
        memcpy(&dsc.header, bin, sizeof(lv_image_header_t));
        dsc.data = bin + sizeof(lv_image_header_t);
        dsc.data_size = (uint32_t)bin_size - (uint32_t)sizeof(lv_image_header_t);
    }

    // 默认显示 neutral
    current_index_ = FindIndex("neutral");
    if (current_index_ < 0) {
        current_index_ = 0;
    }
    return ESP_OK;
}

// -----------------------------------------------------------------------------
// CreateOverlay：全屏透明容器 + 桌宠图片
// -----------------------------------------------------------------------------
void PetAvatar::CreateOverlay()
{
    overlay_ = lv_obj_create(lv_screen_active());
    lv_obj_set_size(overlay_, SCREEN_W, SCREEN_H);
    lv_obj_set_pos(overlay_, 0, 0);
    // 透明背景、不拦截点击（点击是否处理由我们的 indev 状态机决定）
    lv_obj_set_style_bg_opa(overlay_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(overlay_, 0, 0);
    lv_obj_set_style_pad_all(overlay_, 0, 0);
    lv_obj_set_style_shadow_width(overlay_, 0, 0);
    lv_obj_remove_flag(overlay_,
        (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

    image_ = lv_image_create(overlay_);
    lv_image_set_src(image_, &dsc_[current_index_]);
    // 图片默认 pivot 即中心，缩放以中心为基点，与命中测试一致
    RefreshVisual();
}

// -----------------------------------------------------------------------------
// CreateBubble：跟随桌宠的对话气泡（默认隐藏）
// -----------------------------------------------------------------------------
void PetAvatar::CreateBubble()
{
    bubble_ = lv_obj_create(overlay_);
    lv_obj_remove_flag(bubble_,
        (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_scrollbar_mode(bubble_, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_radius(bubble_, 10, 0);
    lv_obj_set_style_border_width(bubble_, 1, 0);
    lv_obj_set_style_border_color(bubble_, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_style_pad_all(bubble_, 8, 0);
    lv_obj_set_style_shadow_width(bubble_, 0, 0);
    // 显式设置不透明背景与整体不透明，避免“看不见”
    lv_obj_set_style_bg_color(bubble_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(bubble_, LV_OPA_COVER, 0);

    bubble_label_ = lv_label_create(bubble_);
    lv_label_set_text(bubble_label_, "");
    lv_label_set_long_mode(bubble_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(bubble_label_, lv_color_hex(0x333333), 0);

    lv_obj_add_flag(bubble_, LV_OBJ_FLAG_HIDDEN);
}

// -----------------------------------------------------------------------------
// RegisterTouchIndev：自建 pointer 输入设备，driver_data 指向本实例
// -----------------------------------------------------------------------------
void PetAvatar::RegisterTouchIndev()
{
    indev_ = lv_indev_create();
    lv_indev_set_type(indev_, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev_, IndevReadCallback);
    lv_indev_set_driver_data(indev_, this);
    // 触摸读取定时器：默认周期 30ms，降到 10ms（100Hz 采样），拖动更跟手
    lv_timer_t *read_timer = lv_indev_get_read_timer(indev_);
    if (read_timer != nullptr) {
        lv_timer_set_period(read_timer, 10);
    }
}

// -----------------------------------------------------------------------------
// PlayPop：情绪切换时“蹦一下”（一次性，自动回到 1.0）
// -----------------------------------------------------------------------------
void PetAvatar::PlayPop()
{
    lv_anim_delete(this, PopExecCb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_exec_cb(&a, PopExecCb);
    lv_anim_set_values(&a, 100, 112);
    lv_anim_set_time(&a, 120);
    lv_anim_set_reverse_duration(&a, 160);
    lv_anim_set_repeat_count(&a, 0);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

// -----------------------------------------------------------------------------
// RefreshVisual：应用位置与缩放（用户缩放 × 情绪弹跳）
// -----------------------------------------------------------------------------
void PetAvatar::RefreshVisual()
{
    if (image_ == nullptr) {
        return;
    }
    lv_obj_set_pos(image_, pos_x_, pos_y_);
    uint32_t zoom = (uint32_t)lroundf(256.0f * scale_ * pop_);
    lv_image_set_scale(image_, zoom);
    UpdateBubble();
}

// -----------------------------------------------------------------------------
// UpdateBubble：根据桌宠当前位置/缩放重新定位气泡，自动避开屏幕边缘
// -----------------------------------------------------------------------------
void PetAvatar::UpdateBubble()
{
    if (bubble_ == nullptr || lv_obj_has_flag(bubble_, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }

    // 强制先布局，拿到真实尺寸
    lv_obj_update_layout(bubble_);
    int bw = lv_obj_get_width(bubble_);
    int bh = lv_obj_get_height(bubble_);

    // 防御：若布局异常返回全屏尺寸，再强制布局一次，避免 clamp 压到 (0,0)
    if (bw >= SCREEN_W || bh >= SCREEN_H) {
        lv_obj_update_layout(bubble_);
        bw = lv_obj_get_width(bubble_);
        bh = lv_obj_get_height(bubble_);
    }

    // 桌宠中心与缩放后的实际半尺寸
    float cx = pos_x_ + SRC_W / 2.0f;
    float cy = pos_y_ + SRC_H / 2.0f;
    float hh = SRC_H / 2.0f * scale_;
    float pet_top = cy - hh;
    float pet_bottom = cy + hh;

    // 水平：气泡中心对齐桌宠中心，再做边界 clamp
    int left = (int)lroundf(cx - bw / 2.0f);
    if (left < 2) left = 2;
    if (left > SCREEN_W - bw - 2) left = SCREEN_W - bw - 2;

    // 垂直：优先桌宠头顶上方；上方空间不足则放到下方
    int top = (int)lroundf(pet_top - 6 - bh);
    if (top < 2) {
        top = (int)lroundf(pet_bottom + 6);
    }
    if (top < 2) top = 2;
    if (top > SCREEN_H - bh - 2) top = SCREEN_H - bh - 2;

    ESP_LOGI(TAG, "UpdateBubble pos(%d,%d) scale %.2f bw=%d bh=%d -> left=%d top=%d",
             pos_x_, pos_y_, scale_, bw, bh, left, top);
    lv_obj_set_pos(bubble_, left, top);
    // 立即强制同步布局，把样式 X/Y 应用到 coords，确保本帧就定位且可读回
    lv_obj_update_layout(bubble_);
    ESP_LOGI(TAG, "UpdateBubble coords now at (%d,%d)",
             (int)lv_obj_get_x(bubble_), (int)lv_obj_get_y(bubble_));
}

// -----------------------------------------------------------------------------
// ReadTouch：触摸状态机（被 LVGL 输入设备回调调用）
// -----------------------------------------------------------------------------
void PetAvatar::ReadTouch(lv_indev_data_t *data)
{
    if (touch_ == nullptr) {
        return;
    }

    // 关键：先通过 I2C 把最新触摸数据读入驱动缓存，否则 get_coordinates 永远为 0
    esp_lcd_touch_read_data(touch_);

    // 再从缓存读取触摸点（最多 2 点）
    uint16_t tx[2] = {0, 0};
    uint16_t ty[2] = {0, 0};
    uint8_t cnt = 0;
    esp_lcd_touch_get_coordinates(touch_, tx, ty, nullptr, &cnt, 2);

    if (cnt >= 2) {
        // ===== 双指：PINCH 捏合缩放 + 中点平移 =====
        int x1 = tx[0], y1 = ty[0];
        int x2 = tx[1], y2 = ty[1];
        float dx = x1 - x2;
        float dy = y1 - y2;
        float dist = sqrtf(dx * dx + dy * dy);
        int mx = (x1 + x2) / 2;
        int my = (y1 + y2) / 2;

        if (mode_ != MODE_PINCH) {
            // 刚进入双指：记录基准，不产生位移
            mode_ = MODE_PINCH;
            last_pinch_dist_ = dist;
            last_mid_x_ = mx;
            last_mid_y_ = my;
        } else if (dist > 1.0f) {
            // 缩放：新距离/旧距离
            float ns = scale_ * (dist / last_pinch_dist_);
            if (ns < SCALE_MIN) ns = SCALE_MIN;
            if (ns > SCALE_MAX) ns = SCALE_MAX;
            scale_ = ns;
            // 中点平移
            pos_x_ += mx - last_mid_x_;
            pos_y_ += my - last_mid_y_;
            ClampPosition();
            last_pinch_dist_ = dist;
            last_mid_x_ = mx;
            last_mid_y_ = my;
            RefreshVisual();
        }

        // 捏合期间对 LVGL 报“已释放”，避免误触发控件
        data->state = LV_INDEV_STATE_RELEASED;
        data->point.x = mx;
        data->point.y = my;
        return;
    }

    if (cnt == 1) {
        int px = tx[0], py = ty[0];

        if (mode_ == MODE_IDLE) {
            // 按下瞬间：判断点在桌宠上还是外部
            if (HitTestPet(px, py)) {
                mode_ = MODE_DRAG;
                last_x_ = px;
                last_y_ = py;
            } else {
                mode_ = MODE_PASS;
            }
        }

        if (mode_ == MODE_DRAG) {
            // 单指拖拽：增量移动
            pos_x_ += px - last_x_;
            pos_y_ += py - last_y_;
            ClampPosition();
            last_x_ = px;
            last_y_ = py;
            RefreshVisual();
            // 桌宠接管手势，对 LVGL 报释放，不触发控件
            data->state = LV_INDEV_STATE_RELEASED;
        } else {
            // PASS：点在外部，正常上报按下，让底层控件接收点击
            data->state = LV_INDEV_STATE_PRESSED;
        }
        data->point.x = px;
        data->point.y = py;
        return;
    }

    // ===== 无触摸点：结束当前手势，回到 IDLE =====
    mode_ = MODE_IDLE;
    data->state = LV_INDEV_STATE_RELEASED;
    data->point.x = last_x_;
    data->point.y = last_y_;
}

// -----------------------------------------------------------------------------
// HitTest：判断点是否落在缩放后的桌宠矩形内（以中心为基点）
// -----------------------------------------------------------------------------
bool PetAvatar::HitTestPet(int x, int y)
{
    float cx = pos_x_ + SRC_W / 2.0f;
    float cy = pos_y_ + SRC_H / 2.0f;
    float hw = SRC_W / 2.0f * scale_;
    float hh = SRC_H / 2.0f * scale_;
    return (fabsf(x - cx) <= hw) && (fabsf(y - cy) <= hh);
}

// -----------------------------------------------------------------------------
// ClampPosition：约束桌宠中心保持在屏幕内，避免完全拖出
// -----------------------------------------------------------------------------
void PetAvatar::ClampPosition()
{
    int cx = pos_x_ + SRC_W / 2;
    int cy = pos_y_ + SRC_H / 2;
    if (cx < 0) cx = 0;
    if (cx > SCREEN_W) cx = SCREEN_W;
    if (cy < 0) cy = 0;
    if (cy > SCREEN_H) cy = SCREEN_H;
    pos_x_ = cx - SRC_W / 2;
    pos_y_ = cy - SRC_H / 2;
}

// -----------------------------------------------------------------------------
// FindIndex：按文件名（不含扩展名）查找资产索引，找不到返回 -1
// -----------------------------------------------------------------------------
int PetAvatar::FindIndex(const char *base_name)
{
    for (int i = 0; i < file_count_; ++i) {
        const char *name = mmap_assets_get_name(assets_, i);
        if (name == nullptr) {
            continue;
        }
        // 文件名形如 "neutral.png"，比较到 '.' 之前
        size_t k = 0;
        while (base_name[k] != '\0' && name[k] == base_name[k]) {
            ++k;
        }
        if (base_name[k] == '\0' && (name[k] == '.' || name[k] == '\0')) {
            return i;
        }
    }
    return -1;
}

// -----------------------------------------------------------------------------
// ResolveFile：把小智情绪名映射到实际立绘文件名（部分情绪共用一张图）
// -----------------------------------------------------------------------------
const char *PetAvatar::ResolveFile(const char *emotion)
{
    if (strcmp(emotion, "shocked") == 0) return "funny";
    if (strcmp(emotion, "silly") == 0) return "happy";
    if (strcmp(emotion, "confused") == 0) return "thinking";
    return emotion;
}

// -----------------------------------------------------------------------------
// SetEmotion：切换到对应情绪立绘，并播放弹跳
// -----------------------------------------------------------------------------
void PetAvatar::SetEmotion(const char *emotion)
{
    const char *file = ResolveFile(emotion);
    int idx = FindIndex(file);
    if (idx < 0) {
        ESP_LOGW(TAG, "no pet image for emotion '%s' (file '%s')", emotion, file);
        return;
    }

    current_index_ = idx;
    DisplayLockGuard lock(display_);
    lv_image_set_src(image_, &dsc_[idx]);
    PlayPop();
}

// -----------------------------------------------------------------------------
// SetBubbleText：设置对话气泡内容并定位；空内容隐藏
// 不使用淡入动画：直接整体不透明，确保立即可见、可稳定复现
// -----------------------------------------------------------------------------
void PetAvatar::SetBubbleText(const char *role, const char *content)
{
    if (content == nullptr || content[0] == '\0') {
        if (bubble_ != nullptr) {
            lv_obj_add_flag(bubble_, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    DisplayLockGuard lock(display_);
    ESP_LOGI(TAG, "bubble role='%s' content='%.40s'", role, content);

    // 先取消隐藏并整体不透明（不做淡入动画，保证立即可见）
    lv_obj_remove_flag(bubble_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(bubble_, LV_OPA_COVER, 0);

    // 更新文本，再按内容宽度自适应气泡宽度（长文本换行）
    lv_label_set_text(bubble_label_, content);

    const lv_font_t *font = lv_obj_get_style_text_font(bubble_label_, 0);
    int32_t text_w = lv_txt_get_width(content, strlen(content), font, 0);
    int max_text_w = BUBBLE_MAX_W - 16;
    int label_w = (text_w > max_text_w) ? max_text_w : text_w;
    if (label_w < 20) label_w = 20;
    lv_obj_set_width(bubble_label_, label_w);
    lv_obj_set_width(bubble_, label_w + 16);
    lv_obj_set_height(bubble_, LV_SIZE_CONTENT);

    // 按角色配色
    if (strcmp(role, "user") == 0) {
        lv_obj_set_style_bg_color(bubble_, lv_color_hex(0xDCF8C6), 0);
        lv_obj_set_style_text_color(bubble_label_, lv_color_hex(0x1A1A1A), 0);
    } else if (strcmp(role, "system") == 0) {
        lv_obj_set_style_bg_color(bubble_, lv_color_hex(0xEEEEEE), 0);
        lv_obj_set_style_text_color(bubble_label_, lv_color_hex(0x666666), 0);
    } else {
        lv_obj_set_style_bg_color(bubble_, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_color(bubble_label_, lv_color_hex(0x333333), 0);
    }
    lv_obj_set_style_border_color(bubble_, lv_color_hex(0xCCCCCC), 0);

    // 强制立即布局，使 CONTENT 高度和实际尺寸在可见状态生效
    lv_obj_update_layout(bubble_);
    ESP_LOGI(TAG, "bubble size: %dx%d",
             (int)lv_obj_get_width(bubble_), (int)lv_obj_get_height(bubble_));

    // 定位（内部会再次强制同步布局并读回真实坐标）
    UpdateBubble();
    ESP_LOGI(TAG, "bubble final at (%d,%d)",
             (int)lv_obj_get_x(bubble_), (int)lv_obj_get_y(bubble_));
}
