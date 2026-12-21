#pragma once

#include "models.hpp"
#include <SDL.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace scarab {

struct UIState {
    ScreenMode screen = ScreenMode::SystemCarousel;
    int highlightedSystem = 0;
    float carouselAnimIndex = 0.0f;
    int focusedGame = 0;
    float gameScrollOffset = 0.0f;
    SortOrder sortOrder = SortOrder::AlphabeticalAsc;
    bool quickMenuOpen = false;
    int quickMenuIndex = 0;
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

    bool loadFonts();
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
    std::map<std::string, SDL_Texture*> imageCache_;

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
    void drawQuickMenu(const UIState& ui,
                       const GameSystem& sys,
                       const HardwareStatus& hw);
    void drawFooterHint(int& x, int y, const std::string& key, const std::string& label, ColorRGB accent);
    void drawToast(const UIState& ui);
};

} // namespace scarab
