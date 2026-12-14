/****************************************************************************
 *  MusicSettings.cpp
 *
 *  音乐设置面板：主界面「音乐设置」按钮打开的独立音量调节页。
 *
 *  设计说明：
 *    1. 面板是叠加在当前场景上的模态 Layer，不切换场景，
 *       因此从主界面、地图、战斗任意界面打开都不会丢失当前进度。
 *    2. 音量写入 UserDefault，下次启动自动恢复。
 *    3. 音频资源尚未到位，统一按 "music" 命名；代码会自动尝试常见
 *       扩展名，找不到文件时只给出提示，不会崩溃。
 *    4. 滑条完全用 DrawNode 绘制，不依赖任何图片资源。
 ****************************************************************************/

#include "cocos2d.h"
#include "SimpleAudioEngine.h"
#include "UIFont.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <new>
#include <string>
#include <utility>
#include <vector>

USING_NS_CC;

namespace {

// ==================== 常量与工具 ====================

// UserDefault 键名。一旦发布就不要再改，否则玩家保存的音量会丢失。
const char* const kVolumeKey = "cardtower.music.volume";

const float kDefaultVolume = 0.7f;   // 首次进入的默认音量
const float kVolumeStep    = 0.1f;   // 每次微调的步长
const float kMinVolume     = 0.0f;
const float kMaxVolume     = 1.0f;

// 滑条尺寸（设计画布单位）。轨道宽 280，滑块半径取轨道高的 1.6 倍。
const float kSliderTrackWidth  = 280.0f;
const float kSliderTrackHeight = 8.0f;
const float kSliderKnobRadius  = kSliderTrackHeight * 1.6f;

// 音乐文件名（不含扩展名）。资源到位前统一叫 music，放在 Resources/ 下；
// 正式文件名确定后只改这一处。
const char* const kMusicBaseName = "music";

float clampVolume(float value) {
    return std::max(kMinVolume, std::min(kMaxVolume, value));
}

// 依次尝试常见音频扩展名，返回第一个真实存在的文件名；都没有则返回空串。
std::string resolveMusicPath() {
    static const std::vector<std::string> extensions = {
        ".mp3", ".ogg", ".wav", ".m4a", ".aac", ".mp4", ""
    };

    auto files = FileUtils::getInstance();

    for (const auto& extension : extensions) {
        const std::string path = std::string(kMusicBaseName) + extension;
        if (files->isFileExist(path)) {
            return path;
        }
    }

    return std::string();
}

float loadSavedVolume() {
    return clampVolume(
        UserDefault::getInstance()->getFloatForKey(kVolumeKey, kDefaultVolume));
}

void saveVolume(float value) {
    UserDefault::getInstance()->setFloatForKey(kVolumeKey, clampVolume(value));
    UserDefault::getInstance()->flush();
}

// SimpleAudioEngine 位于 CocosDenshion 命名空间，必须显式限定；
// USING_NS_CC 只引入 cocos2d，不会把它带进全局作用域。
void applyMusicVolume(float value) {
    CocosDenshion::SimpleAudioEngine::getInstance()
        ->setBackgroundMusicVolume(clampVolume(value));
}

bool isMusicPlaying() {
    return CocosDenshion::SimpleAudioEngine::getInstance()
        ->isBackgroundMusicPlaying();
}

}  // namespace

// ==================== 对外接口 ====================

// 启动背景音乐：先应用已保存的音量，再循环播放 music。
// 资源缺失时静默返回，方便音频文件还没到位时继续开发。
void startBackgroundMusic() {
    auto audio = CocosDenshion::SimpleAudioEngine::getInstance();

    // 先设音量，避免第一帧以引擎默认音量播放后突然跳变。
    // mac 端 CDAudioManager 会把音量暂存在 CDLongAudioSource，
    // 之后 load: 时再套用到实际播放器，所以顺序无关也能生效。
    applyMusicVolume(loadSavedVolume());

    if (audio->isBackgroundMusicPlaying()) {
        return;
    }

    const std::string path = resolveMusicPath();
    if (path.empty()) {
        return;
    }

    audio->playBackgroundMusic(path.c_str(), true);
}

// ============================================================================
//  音量滑条
//
//  轨道、已填充部分、滑块圆点全部用 DrawNode 绘制，
//  支持点击定位与按住拖动，回调只在数值真正变化时触发一次。
// ============================================================================
class VolumeSlider : public Node {
public:
    using Changed = std::function<void(float)>;

    static VolumeSlider* create(float trackWidth,
                                float trackHeight,
                                float value,
                                Changed onChanged) {
        auto node = new (std::nothrow) VolumeSlider();

        if (node && node->initWith(trackWidth, trackHeight, value,
                                   std::move(onChanged))) {
            node->autorelease();
            return node;
        }

        CC_SAFE_DELETE(node);
        return nullptr;
    }

    float value() const { return value_; }

    // 只刷新显示，不触发回调，避免外部同步数值时反复保存。
    void setValue(float value) {
        value_ = clampVolume(value);
        redraw();
    }

private:
    bool initWith(float trackWidth,
                  float trackHeight,
                  float value,
                  Changed onChanged) {
        if (!Node::init()) {
            return false;
        }

        trackWidth_  = std::max(1.0f, trackWidth);
        trackHeight_ = std::max(1.0f, trackHeight);
        knobRadius_  = trackHeight_ * 1.6f;   // 圆点比轨道高，便于抓取
        onChanged_   = std::move(onChanged);

        // 触控热区比可见轨道大一圈，手指点偏一点也能命中。
        setContentSize(Size(trackWidth_ + knobRadius_ * 2, knobRadius_ * 4));

        // 锚点居中，position 就是整个控件的中心，
        // 这样外部只需关心「滑条中心放在哪」，不必自己算半高偏移。
        setAnchorPoint(Vec2(0.5f, 0.5f));

        canvas_ = DrawNode::create();
        addChild(canvas_);

        value_ = clampVolume(value);
        redraw();
        installTouchListener();

        return true;
    }

    void redraw() {
        if (!canvas_) {
            return;
        }

        canvas_->clear();

        const float left   = knobRadius_;
        const float bottom = (getContentSize().height - trackHeight_) * 0.5f;
        const float top    = bottom + trackHeight_;
        const float middle = (bottom + top) * 0.5f;

        // 轨道底色
        canvas_->drawSolidRect(
            Vec2(left, bottom),
            Vec2(left + trackWidth_, top),
            Color4F(0.20f, 0.24f, 0.31f, 1.0f));

        // 已选中的音量
        const float filled = left + trackWidth_ * value_;
        if (filled > left) {
            canvas_->drawSolidRect(
                Vec2(left, bottom),
                Vec2(filled, top),
                Color4F(0.92f, 0.80f, 0.56f, 1.0f));
        }

        // 滑块圆点：外圈浅色 + 内圈金色，和整体配色统一
        canvas_->drawDot(Vec2(filled, middle), knobRadius_,
                         Color4F(0.96f, 0.94f, 0.88f, 1.0f));
        canvas_->drawDot(Vec2(filled, middle), knobRadius_ * 0.5f,
                         Color4F(0.92f, 0.80f, 0.56f, 1.0f));
    }

    void installTouchListener() {
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);

        listener->onTouchBegan = [this](Touch* touch, Event*) {
            if (!isVisible() || !isRunning()) {
                return false;
            }

            const Vec2 local = convertToNodeSpace(touch->getLocation());
            const Size size  = getContentSize();

            // 命中判定放宽一个圆点半径，符合触摸操作习惯。
            if (local.x < -knobRadius_ ||
                local.x > size.width + knobRadius_ ||
                local.y < 0 ||
                local.y > size.height) {
                return false;
            }

            dragging_ = true;
            applyTouchX(local.x);
            return true;
        };

        listener->onTouchMoved = [this](Touch* touch, Event*) {
            if (!dragging_) {
                return;
            }

            applyTouchX(convertToNodeSpace(touch->getLocation()).x);
        };

        listener->onTouchEnded = [this](Touch*, Event*) { dragging_ = false; };
        listener->onTouchCancelled = [this](Touch*, Event*) { dragging_ = false; };

        Director::getInstance()->getEventDispatcher()
            ->addEventListenerWithSceneGraphPriority(listener, this);
    }

    void applyTouchX(float localX) {
        const float value = clampVolume((localX - knobRadius_) / trackWidth_);

        if (std::fabs(value - value_) < 0.0001f) {
            return;
        }

        value_ = value;
        redraw();

        if (onChanged_) {
            onChanged_(value_);
        }
    }

    DrawNode* canvas_ = nullptr;
    Changed onChanged_;

    float trackWidth_  = 0.0f;
    float trackHeight_ = 0.0f;
    float knobRadius_  = 0.0f;
    float value_       = kDefaultVolume;
    bool  dragging_    = false;
};

// ============================================================================
//  音乐设置面板
//
//  版式固定按 480x320 的设计画布计算，再整体等比缩放并居中，
//  与 AppDelegate 里的 designResolutionSize 保持一致。
// ============================================================================
class MusicSettingsLayer : public Layer {
public:
    CREATE_FUNC(MusicSettingsLayer);

    bool init() override {
        if (!Layer::init()) {
            return false;
        }

        const Size visible = Director::getInstance()->getVisibleSize();
        const Vec2 origin  = Director::getInstance()->getVisibleOrigin();

        scale_  = std::min(visible.width / 480.0f, visible.height / 320.0f);
        center_ = origin + Vec2(visible.width * 0.5f, visible.height * 0.5f);
        volume_ = loadSavedVolume();
        lastVolume_ = volume_ > 0.0001f ? volume_ : kDefaultVolume;

        buildBackground(visible, origin);
        buildPanel();
        buildWidgets();

        applyMusicVolume(volume_);
        refreshVolumeText();
        refreshMuteButton();
        refreshPreviewButton();
        refreshStatus();
        installKeyboardListener();

        return true;
    }

private:
    // ---------- 布局辅助：设计坐标 -> 屏幕坐标 ----------

    Vec2 at(float x, float y) const {
        return center_ + Vec2(x * scale_, y * scale_);
    }

    float scaled(float designValue) const {
        return designValue * scale_;
    }

    // ---------- 构建 ----------

    void buildBackground(const Size& visible, const Vec2& origin) {
        // 半透明遮罩：压暗下层界面，同时拦截点击，避免误触底层按钮。
        auto dim = LayerColor::create(Color4B(0, 0, 0, 160),
                                      visible.width, visible.height);
        dim->setPosition(origin);
        addChild(dim, 0);

        // 遮罩的监听器最后才会收到触摸（z 最小），因此只有点击面板外
        // 或没被任何控件认领的触摸才会走到这里，此时关闭面板。
        auto listener = EventListenerTouchOneByOne::create();
        listener->setSwallowTouches(true);
        listener->onTouchBegan = [this](Touch*, Event*) {
            close();
            return true;
        };
        Director::getInstance()->getEventDispatcher()
            ->addEventListenerWithSceneGraphPriority(listener, dim);
    }

    void buildPanel() {
        panel_ = LayerColor::create(Color4B(28, 34, 48, 255),
                                    scaled(400), scaled(240));
        panel_->setPosition(at(-200, -120));
        addChild(panel_, 1);

        // 纯色面板加一圈细描边，层次更清楚。
        auto border = DrawNode::create();
        border->drawRect(at(-200, -120), at(200, 120),
                         Color4F(0.42f, 0.48f, 0.58f, 1.0f));
        addChild(border, 2);

        // 面板自身吞掉落在面板内的点击，否则会被遮罩误判为「点了外部」
        // 而关闭。必须做命中判定：若无条件返回 true，它会抢在遮罩之前
        // 吃掉所有触摸，导致面板外点击永远无法关闭。
        auto swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [this](Touch* touch, Event*) {
            const Vec2 local =
                panel_->convertToNodeSpace(touch->getLocation());
            const Size size = panel_->getContentSize();

            return local.x >= 0 && local.y >= 0 &&
                   local.x <= size.width && local.y <= size.height;
        };
        Director::getInstance()->getEventDispatcher()
            ->addEventListenerWithSceneGraphPriority(swallow, panel_);
    }

    void buildWidgets() {
        label(u8"音乐设置", 26, Vec2(0, 88), Color3B(235, 204, 143));

        volumeLabel_ = label("", 18, Vec2(0, 46), Color3B(230, 235, 245));

        // 滑条锚点居中，位置直接给控件中心 (0, 0)；
        // 轨道在内容盒内左右对称，所以轨道中心正好落在 x = 0。
        slider_ = VolumeSlider::create(
            kSliderTrackWidth, kSliderTrackHeight, volume_,
            [this](float value) { setVolume(value, true); });

        if (slider_) {
            slider_->setScale(scale_);
            slider_->setPosition(at(0, 0));
            addChild(slider_, 3);
        }

        button(u8"- 10%", Vec2(-118, -32), [this] { stepVolume(-kVolumeStep); });
        button(u8"+ 10%", Vec2( 118, -32), [this] { stepVolume( kVolumeStep); });
        muteButton_ = button(u8"静音", Vec2(0, -32), [this] { toggleMute(); });

        previewButton_ = button(u8"停止音乐", Vec2(0, -68),
                                [this] { togglePreview(); });

        statusLabel_ = label("", 12, Vec2(0, -88), Color3B(160, 172, 192));

        button(u8"关闭", Vec2(0, -108), [this] { close(); }, 18);
    }

    Label* label(const std::string& text,
                 float designFontSize,
                 const Vec2& position,
                 Color3B color = Color3B::WHITE) {
        auto node = Label::createWithSystemFont(
            text, uiFontName(), scaled(designFontSize));

        node->setPosition(at(position.x, position.y));
        node->setColor(color);
        addChild(node, 5);

        return node;
    }

    MenuItemLabel* button(const std::string& title,
                          const Vec2& position,
                          const std::function<void()>& callback,
                          float designFontSize = 18) {
        auto item = MenuItemLabel::create(
            Label::createWithSystemFont(title, uiFontName(),
                                        scaled(designFontSize)),
            [callback](Ref*) { callback(); });

        auto menu = Menu::create(item, nullptr);
        menu->setPosition(at(position.x, position.y));
        addChild(menu, 6);

        return item;
    }

    void installKeyboardListener() {
        // 桌面端按 ESC 也能关闭，避免必须用鼠标点。
        auto listener = EventListenerKeyboard::create();
        listener->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            if (code == EventKeyboard::KeyCode::KEY_ESCAPE) {
                close();
            }
        };
        Director::getInstance()->getEventDispatcher()
            ->addEventListenerWithSceneGraphPriority(listener, this);
    }

    // ---------- 音量逻辑 ----------

    // fromSlider 为 true 表示数值已经在滑条内部更新过，不需要回写。
    void setVolume(float value, bool fromSlider) {
        volume_ = clampVolume(value);

        if (!fromSlider && slider_) {
            slider_->setValue(volume_);
        }

        applyMusicVolume(volume_);
        saveVolume(volume_);

        if (volume_ > 0.0001f) {
            lastVolume_ = volume_;
        }

        refreshVolumeText();
        refreshMuteButton();
    }

    void stepVolume(float delta) {
        setVolume(volume_ + delta, false);
    }

    void toggleMute() {
        if (volume_ > 0.0001f) {
            lastVolume_ = volume_;
            setVolume(0.0f, false);
        } else {
            setVolume(lastVolume_ > 0.0001f ? lastVolume_ : kDefaultVolume, false);
        }
    }

    void togglePreview() {
        auto audio = CocosDenshion::SimpleAudioEngine::getInstance();
        const std::string path = resolveMusicPath();

        if (path.empty()) {
            refreshStatus();
            return;
        }

        if (isMusicPlaying()) {
            audio->stopBackgroundMusic();
        } else {
            applyMusicVolume(volume_);
            audio->playBackgroundMusic(path.c_str(), true);
        }

        refreshPreviewButton();
        refreshStatus();
    }

    // ---------- 界面刷新 ----------

    void refreshVolumeText() {
        if (!volumeLabel_) {
            return;
        }

        const int percent = static_cast<int>(std::lround(volume_ * 100.0f));

        volumeLabel_->setString(
            percent == 0
                ? u8"音量 0%（已静音）"
                : u8"音量 " + std::to_string(percent) + "%");
    }

    void refreshMuteButton() {
        if (muteButton_) {
            muteButton_->setString(volume_ > 0.0001f ? u8"静音" : u8"恢复音量");
        }
    }

    void refreshPreviewButton() {
        if (previewButton_) {
            previewButton_->setString(isMusicPlaying() ? u8"停止音乐" : u8"试听音乐");
        }
    }

    void refreshStatus() {
        if (!statusLabel_) {
            return;
        }

        const std::string path = resolveMusicPath();

        if (path.empty()) {
            statusLabel_->setString(u8"未找到音乐文件，请把 music.mp3 放入 Resources");
            statusLabel_->setColor(Color3B(255, 160, 130));
            return;
        }

        statusLabel_->setString(
            u8"音乐文件：" + path + (isMusicPlaying() ? u8"（播放中）" : u8"（未播放）"));
        statusLabel_->setColor(Color3B(150, 200, 170));
    }

    // ---------- 关闭 ----------

    void close() {
        if (closing_) {
            return;
        }

        closing_ = true;
        saveVolume(volume_);

        // 延迟一帧再移除：避免在触摸派发过程中直接删除正在回调的节点。
        scheduleOnce([this](float) { removeFromParent(); }, 0.0f, "close");
    }

    // ---------- 成员 ----------

    Vec2  center_ = Vec2::ZERO;
    float scale_  = 1.0f;

    float volume_     = kDefaultVolume;
    float lastVolume_ = kDefaultVolume;   // 静音前的音量，用于恢复
    bool  closing_    = false;

    LayerColor*    panel_         = nullptr;
    VolumeSlider*  slider_        = nullptr;
    Label*         volumeLabel_   = nullptr;
    Label*         statusLabel_   = nullptr;
    MenuItemLabel* muteButton_    = nullptr;
    MenuItemLabel* previewButton_ = nullptr;
};

// ==================== 对外接口 ====================

// 打开音乐设置面板。重复点击不会叠出多个面板。
void showMusicSettings() {
    auto scene = Director::getInstance()->getRunningScene();

    if (!scene) {
        return;
    }

    if (scene->getChildByName("MusicSettingsLayer")) {
        return;
    }

    auto layer = MusicSettingsLayer::create();

    if (!layer) {
        return;
    }

    layer->setName("MusicSettingsLayer");

    // z 值取大，保证盖在所有界面之上。
    scene->addChild(layer, 10000);
}