#pragma once

#include "models.hpp"
#include <SDL.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace scarab {

struct UIState {
    static constexpr uint32_t introMs = 1550;
    bool introActive = false;
    uint32_t introStart = 0;
    ScreenMode screen = ScreenMode::SystemCarousel;
    int highlightedSystem = 0;
    float carouselAnimIndex = 0.0f;
    int focusedGame = 0;
    float gameScrollOffset = 0.0f;
    SortOrder sortOrder = SortOrder::AlphabeticalAsc;

    QuickView quickView = QuickView::None;
    int quickMenuIndex = 0;
    int netMenuIndex = 0;
    int rgbMenuIndex = 0;
    int romImpIndex = 0;
    int emuMgrIndex = 0;
    int updaterIndex = 0;
    int folderIndex = 0;
    std::vector<std::string> folders, trail;
    std::string folderSystem, chosenFolder, storageStatus;
    int optionIndex = 0;
    int bindIndex = 0;
    bool listening = false;
    std::string buttons = "0123456789";
    std::string keyName(int action) const {
        static const char* names[] = {"A","B","X","Y","L1","R1","L3","R3","SELECT","START"};
        return names[buttons.at(action) - '0'];
    }
    struct OptionRow { std::string key, label, value; bool engine = false; };
    std::vector<OptionRow> options;

    // On-screen gamepad keyboard for Wi-Fi password entry
    std::string wifiTargetSsid;
    std::string wifiPasswordBuf;
    int kbRow = 0;
    int kbCol = 0;
    bool kbShift = false;

    ControllerLiveState ctrlLive;

    std::string toastText;
    uint32_t toastExpireTick = 0;
    int totalScannedRoms = 0;
    bool demoModeActive = false;
};

struct FontAtlas;

class ScarabRenderer {
public:
    ScarabRenderer(SDL_Renderer* renderer, int width, int height);
    ~ScarabRenderer();

    bool loadFonts(int percent = 100);
    void render(const UIState& ui,
                const std::vector<GameSystem>& systems,
                const std::map<std::string, std::vector<RomEntry>>& romsBySystem,
                const std::vector<RomEntry>& activeGames,
                const HardwareStatus& hw);

    bool saveScreenshotBMP(const std::string& path);

private:
    SDL_Renderer* ren_;
    int w_;
    int h_;
    std::unique_ptr<FontAtlas> fontSmall_;
    std::unique_ptr<FontAtlas> fontBody_;
    std::unique_ptr<FontAtlas> fontTitle_;
    std::unique_ptr<FontAtlas> fontHero_;
    std::string splashPath_;
    SDL_Texture* logoTex_ = nullptr;
    struct Image { SDL_Texture* texture; uint64_t bytes, used; };
    std::map<std::string, Image> imageCache_;
    uint64_t imageBytes_ = 0, imageTick_ = 0;

    void setColor(ColorRGB c, uint8_t alphaOverride = 255);
    void fillRect(int x, int y, int w, int h, ColorRGB c, uint8_t alpha = 255);
    void fillGradientV(int x, int y, int w, int h, ColorRGB top, ColorRGB bottom, uint8_t alpha = 255);
    void drawBorder(int x, int y, int w, int h, int thickness, ColorRGB c, uint8_t alpha = 255);
    void drawCircle(int cx, int cy, int r, ColorRGB c, uint8_t alpha, bool filled);
    void drawLineThick(int x1, int y1, int x2, int y2, int thickness, ColorRGB c, uint8_t alpha = 255);

    int measureText(const FontAtlas* font, const std::string& text) const;
    void drawText(const FontAtlas* font, const std::string& text, int x, int y, ColorRGB c, uint8_t alpha = 255);
    void drawTextCentered(const FontAtlas* font, const std::string& text, int cx, int y, ColorRGB c, uint8_t alpha = 255);
    void drawTextClipped(const FontAtlas* font, const std::string& text, int x, int y, int maxW, ColorRGB c, uint8_t alpha = 255);
    void drawTextWrapped(const FontAtlas* font, const std::string& text, int x, int y, int maxW, int maxLines, int lineH, ColorRGB c, uint8_t alpha = 255);

    void drawIntro(uint32_t elapsed);
    void drawNeonFlow(int centerY, float phase);
    void drawScarabLogo(int x, int y, int size);
    void drawStylizedCartridge(int x, int y, int w, int h, const RomEntry& rom, ColorRGB sig);
    SDL_Texture* loadImageCached(const std::string& path);

    void drawTopHud(const UIState& ui, const HardwareStatus& hw, ColorRGB accent);
    void drawCarouselScreen(const UIState& ui,
                            const std::vector<GameSystem>& systems,
                            const std::map<std::string, std::vector<RomEntry>>& romsBySystem,
                            const HardwareStatus& hw);
    void drawGameListScreen(const UIState& ui,
                            const GameSystem& sys,
                            const std::vector<RomEntry>& games,
                            const HardwareStatus& hw);
    void drawQuickMenu(const UIState& ui, const GameSystem& sys, const HardwareStatus& hw);
    void drawNetworkModal(const UIState& ui, const HardwareStatus& hw);
    void drawWifiKeyboardModal(const UIState& ui);
    void drawRgbLightsModal(const UIState& ui, const HardwareStatus& hw);
    void drawControllerTestModal(const UIState& ui, const HardwareStatus& hw);
    void drawRomImporterModal(const UIState& ui, const HardwareStatus& hw);
    void drawEmulatorManagerModal(const UIState& ui, const std::vector<GameSystem>& systems, const HardwareStatus& hw);
    void drawUpdaterModal(const UIState& ui, const HardwareStatus& hw);
    void drawFooterHint(int& x, int y, const std::string& key, const std::string& label, ColorRGB accent);
    void drawToast(const UIState& ui);
};

} // namespace scarab
