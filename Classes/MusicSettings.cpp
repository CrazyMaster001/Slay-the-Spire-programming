/****************************************************************************
 *  MusicSettings.cpp
 *
 *  音乐设置面板：主界面「音乐设置」按钮打开的独立音量调节页。
 *
 *  设计说明：
 *    1. 面板是叠加在当前场景上的模态 Layer，不切换场景，
 *       因此从主界面、地图、战斗任意界面打开都不会丢失当前进度。
 *    2. 音量写入 UserDefault，下次启动自动恢复。
 *    3. 背景音乐随游戏启动，切换场景时持续播放。
 *    4. 滑条完全用 DrawNode 绘制，不依赖任何图片资源。
 ****************************************************************************/

#include "cocos2d.h"
#include "MusicSettings.h"
#include "StageLayout.h"
#include "audio/include/AudioEngine.h"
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

// 引擎接收归一化音量，界面以百分比显示。原版默认半音量，按钮每次增减十个百分点。
// 保持直接除以 100 得到单精度步长，避免从已取整的显示值反推拖动位置。
constexpr float kMinVolume = 0, kMaxVolume = 1;
constexpr int kPercentScale = 100, kStepPercent = 10;
constexpr float kDefaultVolume = (kMinVolume + kMaxVolume) / 2;
constexpr float kVolumeStep = static_cast<float>(kStepPercent) / kPercentScale;

// 沿用原版的万分之一满量程容差。两者可独立调整，前者过滤拖动抖动，后者吸收连续减法残差。
// 静音按钮比较原始值，文字按整数百分比四舍五入。极小的正音量可能显示 0% 但仍可按下静音。
constexpr float kSliderChangeEpsilon = .0001f;
constexpr float kMuteThreshold = .0001f;

bool isAudible(float volume) { return volume > kMuteThreshold; }

int volumePercent(float volume) {
    return static_cast<int>(std::lround(volume * kPercentScale));
}

// 以应用画布中心为原点，向右、向上为正。以下边距、字号和行距均沿用原面板的设计单位。
// 半宽和半高从画布四边等量内收，背景、描边和点击判定共用同一矩形。
constexpr float kMargin = 40;
constexpr float kHalfWidth = stage::kAppWidth / 2 - kMargin;
constexpr float kHalfHeight = stage::kAppHeight / 2 - kMargin;

// 轨道两端给圆点和触摸留白。最小宽高取一个设计单位，避免触摸换算时除零或圆点消失。
constexpr float kTrackInset = 60, kSliderTrackHeight = 8, kMinTrackSize = 1;
constexpr float kSliderTrackWidth = 2 * (kHalfWidth - kTrackInset);
constexpr float kKnobRatio = 1.6f;    // 圆点半径相对轨道高度的倍数
constexpr float kCoreRatio = .5f;     // 金色内芯半径为外圈半径的一半
constexpr float kTouchDiameters = 2;  // 纵向热区取两个圆点直径

// 中线放滑条。上方由标题向下排署名和音量，下方按整行间距排微调和试听。
// 关闭按钮贴近底边，许可信息在它上面一行。左右微调按钮关于静音按钮镜像。
constexpr float kTitleInset = 32, kTitleToCredit = 23, kCreditToVolume = 28;
constexpr float kTitleY = kHalfHeight - kTitleInset;
constexpr float kCreditY = kTitleY - kTitleToCredit;
constexpr float kVolumeY = kCreditY - kCreditToVolume;
constexpr float kRowPitch = 32, kStepInset = 82;
constexpr float kStepX = kHalfWidth - kStepInset;
constexpr float kPreviewY = -2 * kRowPitch;
constexpr float kCloseInset = 13, kLicenseToClose = 18;
constexpr float kCloseY = -kHalfHeight + kCloseInset;
constexpr float kLicenseY = kCloseY + kLicenseToClose;

// 音乐面板按较小的应用画布缩放，独立于冒险画布的字号。长许可链接用最小一档以保持单行。
constexpr float kTitleFont = 26, kVolumeFont = 18, kButtonFont = 18;
constexpr float kWarningFont = 14, kCreditFont = 13, kLicenseFont = 11;
const Color3B kCreditColor(185, 198, 216);      // 署名与许可共用低对比度的蓝灰文字
const Color4B kPanelColor(28, 34, 48, 255);     // 深色不透明底板
const Color4F kBorderColor(.42f, .48f, .58f, 1);
const Color4B kDimColor(0, 0, 0, 160);         // 半透明黑色，保留主界面轮廓

// 层级也影响触摸分发顺序。保留原有间隔，让控件先于底板和遮罩接收事件。
constexpr int kOverlayDepth = 10000;  // 整个模态层覆盖场景内所有控件和浮字
enum PanelDepth { kShade = 0, kPanel = 1, kBorder = 2, kSlider = 3, kLabel = 5, kMenu = 6 };
using cocos2d::experimental::AudioEngine;
const char* const kMusicBaseName = "music";
int musicId = AudioEngine::INVALID_AUDIO_ID;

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

// 异步加载期间也保留同一个播放实例，避免重复启动。
bool hasMusic() {
    return AudioEngine::getState(musicId) != AudioEngine::AudioState::ERROR;
}

}  // namespace

void startBackgroundMusic() {
    const auto path = resolveMusicPath();
    if (!path.empty() && !hasMusic()) {
        musicId = AudioEngine::play2d(path, true, loadSavedVolume());
    }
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

        trackWidth_  = std::max(kMinTrackSize, trackWidth);
        trackHeight_ = std::max(kMinTrackSize, trackHeight);
        knobRadius_  = trackHeight_ * kKnobRatio;   // 圆点比轨道高，便于抓取
        onChanged_   = std::move(onChanged);

        // 触控热区比可见轨道大一圈，手指点偏一点也能命中。
        const float diameter = 2 * knobRadius_;
        setContentSize(Size(trackWidth_ + diameter, diameter * kTouchDiameters));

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

        const Color4F trackColor(.20f, .24f, .31f, 1);
        const Color4F activeColor(.92f, .80f, .56f, 1);  // 填充条和滑块内圈同色
        const Color4F rimColor(.96f, .94f, .88f, 1);
        // 轨道底色
        canvas_->drawSolidRect(
            Vec2(left, bottom),
            Vec2(left + trackWidth_, top),
            trackColor);

        // 已选中的音量
        const float filled = left + trackWidth_ * value_;
        if (filled > left) {
            canvas_->drawSolidRect(
                Vec2(left, bottom),
                Vec2(filled, top),
                activeColor);
        }

        // 滑块圆点：外圈浅色 + 内圈金色，和整体配色统一
        canvas_->drawDot(Vec2(filled, middle), knobRadius_,
                         rimColor);
        canvas_->drawDot(Vec2(filled, middle), knobRadius_ * kCoreRatio,
                         activeColor);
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

        if (std::fabs(value - value_) < kSliderChangeEpsilon) {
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

        scale_  = std::min(visible.width / stage::kAppWidth, visible.height / stage::kAppHeight);
        center_ = origin + Vec2(visible.width * 0.5f, visible.height * 0.5f);
        volume_ = loadSavedVolume();
        lastVolume_ = isAudible(volume_) ? volume_ : kDefaultVolume;

        buildBackground(visible, origin);
        buildPanel();
        buildWidgets();

        refreshVolumeText();
        refreshMuteButton();
        refreshPreviewButton();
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
        auto dim = LayerColor::create(kDimColor,
                                      visible.width, visible.height);
        dim->setPosition(origin);
        addChild(dim, kShade);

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
        panel_ = LayerColor::create(kPanelColor,
                                    scaled(2 * kHalfWidth), scaled(2 * kHalfHeight));
        panel_->setPosition(at(-kHalfWidth, -kHalfHeight));
        addChild(panel_, kPanel);

        // 纯色面板加一圈细描边，层次更清楚。
        auto border = DrawNode::create();
        border->drawRect(at(-kHalfWidth, -kHalfHeight), at(kHalfWidth, kHalfHeight),
                         kBorderColor);
        addChild(border, kBorder);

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
        label(u8"音乐设置", kTitleFont, Vec2(0, kTitleY), stage::ink::title);

        volumeLabel_ = label("", kVolumeFont, Vec2(0, kVolumeY), stage::ink::body);

        // 滑条锚点居中，位置直接给控件中心 (0, 0)；
        // 轨道在内容盒内左右对称，所以轨道中心正好落在 x = 0。
        slider_ = VolumeSlider::create(
            kSliderTrackWidth, kSliderTrackHeight, volume_,
            [this](float value) { setVolume(value, true); });

        if (slider_) {
            slider_->setScale(scale_);
            slider_->setPosition(at(0, 0));
            addChild(slider_, kSlider);
        }

        const auto stepText = std::to_string(volumePercent(kVolumeStep)) + "%";
        button("- " + stepText, Vec2(-kStepX, -kRowPitch), [this] { stepVolume(-kVolumeStep); });
        button("+ " + stepText, Vec2(kStepX, -kRowPitch), [this] { stepVolume(kVolumeStep); });
        muteButton_ = button(u8"静音", Vec2(0, -kRowPitch), [this] { toggleMute(); });

        const Vec2 previewPosition(0, kPreviewY);
        const auto path = resolveMusicPath();
        if (!path.empty()) {
            previewButton_ = button(u8"停止音乐", previewPosition,
                                    [this] { togglePreview(); });
        } else {
            label(u8"未找到音乐文件 music.mp3", kWarningFont, previewPosition, stage::ink::warning);
        }

        if (path == "music.mp3") {
            label("The Path of the Goblin King   /   Kevin MacLeod",
                  kCreditFont, Vec2(0, kCreditY), kCreditColor);
            label("incompetech.com    CC BY 4.0    creativecommons.org/licenses/by/4.0/",
                  kLicenseFont, Vec2(0, kLicenseY), kCreditColor);
        }

        button(u8"关闭", Vec2(0, kCloseY), [this] { close(); });
    }

    Label* label(const std::string& text,
                 float designFontSize,
                 const Vec2& position,
                 Color3B color = Color3B::WHITE) {
        auto node = Label::createWithSystemFont(
            text, uiFontName(), scaled(designFontSize));

        node->setPosition(at(position.x, position.y));
        node->setColor(color);
        addChild(node, kLabel);

        return node;
    }

    MenuItemLabel* button(const std::string& title,
                          const Vec2& position,
                          const std::function<void()>& callback,
                          float designFontSize = kButtonFont) {
        auto item = MenuItemLabel::create(
            Label::createWithSystemFont(title, uiFontName(),
                                        scaled(designFontSize)),
            [callback](Ref*) { callback(); });

        auto menu = Menu::create(item, nullptr);
        menu->setPosition(at(position.x, position.y));
        addChild(menu, kMenu);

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

        AudioEngine::setVolume(musicId, volume_);
        saveVolume(volume_);

        if (isAudible(volume_)) {
            lastVolume_ = volume_;
        }

        refreshVolumeText();
        refreshMuteButton();
    }

    void stepVolume(float delta) {
        setVolume(volume_ + delta, false);
    }

    void toggleMute() {
        if (isAudible(volume_)) {
            lastVolume_ = volume_;
            setVolume(kMinVolume, false);
        } else {
            setVolume(isAudible(lastVolume_) ? lastVolume_ : kDefaultVolume, false);
        }
    }

    void togglePreview() {
        if (hasMusic()) {
            AudioEngine::stop(musicId);
            musicId = AudioEngine::INVALID_AUDIO_ID;
        } else {
            startBackgroundMusic();
        }

        refreshPreviewButton();
    }

    // ---------- 界面刷新 ----------

    void refreshVolumeText() {
        if (!volumeLabel_) {
            return;
        }

        const int percent = volumePercent(volume_);

        volumeLabel_->setString(
            percent == 0
                ? u8"音量 0%（已静音）"
                : u8"音量 " + std::to_string(percent) + "%");
    }

    void refreshMuteButton() {
        if (muteButton_) {
            muteButton_->setString(isAudible(volume_) ? u8"静音" : u8"恢复音量");
        }
    }

    void refreshPreviewButton() {
        if (previewButton_) {
            previewButton_->setString(hasMusic() ? u8"停止音乐" : u8"播放音乐");
        }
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
    scene->addChild(layer, kOverlayDepth);
}
