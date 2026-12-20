#pragma once
#include <client/feature/module/HUDModule.h>
#include <client/event/events/RenderLayerEvent.h>
#include <mc/common/client/gui/controls/UIControl.h>

class Chat : public HUDModule {
public:
    Chat();
    virtual ~Chat() {};

    void render(DrawUtil& ctx, bool isDefault, bool inEditor) override;
    virtual bool forceMinecraftRenderer() override { return true; }

    void afterLoadConfig() override;

private:
    void onText(Event&);
    void onLatiteMessage(Event&);
    void onRenderLayer(Event&);
    void logChatControls(SDK::UIControl* root);

    void addMessage(std::string const& message);

    struct ChatMessage {
        std::chrono::system_clock::time_point timeCreated;
        std::string content = "";
        int duplicate = 1;
        float animation = 0.f;

        // Wrapping a line means one text measurement per character. Doing that every frame for
        // every message was hundreds of text layouts a frame, so the result is kept here and only
        // rebuilt when the message or the chat width changes.
        std::wstring wrapped;
        float wrappedHeight = 0.f;
        float wrappedFor = -1.f;
        float wrappedSize = -1.f;
        int wrappedDuplicate = -1;

        ChatMessage(std::string content)
            : content(std::move(content)) {
            timeCreated = std::chrono::system_clock::now();
        }
    };

    std::vector<ChatMessage> messages;
    int maxMessages = 15;
	float textSize = 30.f;
	float messageHeight = 30.f;

    ValueType chatWidth = FloatValue(500.f);
	ValueType chatLines = FloatValue(15.f);
	ValueType textSizeSetting = FloatValue(30.f);
	ValueType showBackground = BoolValue(true);
	ValueType hideVanillaPanel = BoolValue(true);
	bool vanillaMoved = false;
	float chatPanelBaseX = 1e9f;
	bool loggedTree = false;
	bool hideLogged = false;
    ValueType backgroundColor = ColorValue(0.f, 0.f, 0.f, 0.5f);
    ValueType textColor = ColorValue(1.f, 1.f, 1.f, 1.f);
    ValueType antiSpam = BoolValue(true);
    ValueType animations = BoolValue(true);
    ValueType animationSpeed = FloatValue(1.f);
    ValueType messageDuration = FloatValue(6.f);

    static constexpr int anchor_auto = 0;
    static constexpr int anchor_top = 0;
    static constexpr int anchor_bottom = 1;
    EnumData anchorData;

    SDK::UIControl* chatStack = nullptr;

};

