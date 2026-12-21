#include "renderer.hpp"
#include "hw_control.hpp"
#include "launcher.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace scarab {

namespace {
constexpr ColorRGB kPitchBlack  = {0, 0, 0};
constexpr ColorRGB kSurface     = {18, 18, 22};
constexpr ColorRGB kSurfaceAlt  = {26, 22, 36};
constexpr ColorRGB kBorderDim   = {44, 44, 52};
constexpr ColorRGB kNeonPurple  = {157, 78, 221};
constexpr ColorRGB kTechViolet  = {123, 44, 191};
constexpr ColorRGB kWhite       = {245, 245, 248};
constexpr ColorRGB kTextDim     = {150, 150, 165};
constexpr ColorRGB kGreenOk     = {82, 183, 136};
constexpr ColorRGB kGoldStar    = {255, 183, 3};
constexpr ColorRGB kAlertRed    = {239, 71, 111};
} // namespace

struct FontAtlas {
    SDL_Texture* tex = nullptr;
    stbtt_bakedchar cdata[96]{};
    int atlasW = 512;
    int atlasH = 512;
    float pixelHeight = 18.0f;

    ~FontAtlas() {
        if (tex) SDL_DestroyTexture(tex);
    }
};

static std::unique_ptr<FontAtlas> buildFontAtlas(SDL_Renderer* ren, const std::vector<unsigned char>& ttf, float pxHeight) {
    auto atlas = std::make_unique<FontAtlas>();
    atlas->pixelHeight = pxHeight;
    atlas->atlasW = (pxHeight > 28.0f) ? 1024 : 512;
    atlas->atlasH = (pxHeight > 28.0f) ? 1024 : 512;

    std::vector<unsigned char> bitmap(static_cast<size_t>(atlas->atlasW) * atlas->atlasH, 0);
    stbtt_BakeFontBitmap(ttf.data(), 0, pxHeight, bitmap.data(), atlas->atlasW, atlas->atlasH, 32, 96, atlas->cdata);

    std::vector<uint32_t> rgba(static_cast<size_t>(atlas->atlasW) * atlas->atlasH);
    for (size_t i = 0; i < bitmap.size(); ++i) {
        uint8_t a = bitmap[i];
        rgba[i] = (static_cast<uint32_t>(a) << 24) | 0x00FFFFFFu;
    }

    SDL_Surface* surf = SDL_CreateRGBSurfaceFrom(
        rgba.data(), atlas->atlasW, atlas->atlasH, 32, atlas->atlasW * 4,
        0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0xFF000000u);
    if (surf) {
        atlas->tex = SDL_CreateTextureFromSurface(ren, surf);
        SDL_SetTextureBlendMode(atlas->tex, SDL_BLENDMODE_BLEND);
        SDL_FreeSurface(surf);
    }
    return atlas;
}

ScarabRenderer::ScarabRenderer(SDL_Renderer* renderer, int width, int height)
    : ren_(renderer), w_(width), h_(height) {}

ScarabRenderer::~ScarabRenderer() {
    for (auto& [_, tex] : imageCache_) {
        if (tex) SDL_DestroyTexture(tex);
    }
}

bool ScarabRenderer::loadFonts() {
    const char* candidates[] = {
        "/usr/share/retroarch-assets/fonts/TitilliumWeb-Bold.ttf",
        "/usr/share/retroarch-assets/fonts/OpenSans-Bold.ttf",
        "/usr/share/retroarch-assets/fonts/DejaVuSans.ttf",
        "/usr/share/retroarch-assets/ozone/bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/lib/touchHLE/touchHLE_fonts/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };

    std::string chosen;
    for (const char* p : candidates) {
        if (fs::exists(p)) {
            chosen = p;
            break;
        }
    }
    if (chosen.empty()) return false;

    std::ifstream in(chosen, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    auto size = in.tellg();
    in.seekg(0, std::ios::beg);
    std::vector<unsigned char> data(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), size);

    fontSmall_ = buildFontAtlas(ren_, data, 15.0f);
    fontBody_  = buildFontAtlas(ren_, data, 20.0f);
    fontTitle_ = buildFontAtlas(ren_, data, 28.0f);
    fontHero_  = buildFontAtlas(ren_, data, 40.0f);
    return fontBody_ && fontBody_->tex != nullptr;
}

void ScarabRenderer::setColor(ColorRGB c, uint8_t alphaOverride) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, alphaOverride);
}

void ScarabRenderer::fillRect(int x, int y, int w, int h, ColorRGB c, uint8_t alpha) {
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    setColor(c, alpha);
    SDL_Rect r{x, y, w, h};
    SDL_RenderFillRect(ren_, &r);
}

void ScarabRenderer::fillGradientV(int x, int y, int w, int h, ColorRGB top, ColorRGB bottom, uint8_t alpha) {
    if (h <= 0 || w <= 0) return;
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    int steps = std::min(h, 64);
    for (int i = 0; i < steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(std::max(1, steps - 1));
        ColorRGB cur{
            static_cast<uint8_t>(top.r + (bottom.r - top.r) * t),
            static_cast<uint8_t>(top.g + (bottom.g - top.g) * t),
            static_cast<uint8_t>(top.b + (bottom.b - top.b) * t)
        };
        int y0 = y + (i * h) / steps;
        int y1 = y + ((i + 1) * h) / steps;
        setColor(cur, alpha);
        SDL_Rect r{x, y0, w, std::max(1, y1 - y0)};
        SDL_RenderFillRect(ren_, &r);
    }
}

void ScarabRenderer::drawBorder(int x, int y, int w, int h, int thickness, ColorRGB c, uint8_t alpha) {
    fillRect(x, y, w, thickness, c, alpha);
    fillRect(x, y + h - thickness, w, thickness, c, alpha);
    fillRect(x, y, thickness, h, c, alpha);
    fillRect(x + w - thickness, y, thickness, h, c, alpha);
}

void ScarabRenderer::drawCircle(int cx, int cy, int r, ColorRGB c, uint8_t alpha, bool filled) {
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    setColor(c, alpha);
    if (filled) {
        for (int dy = -r; dy <= r; ++dy) {
            int dx = static_cast<int>(std::sqrt(static_cast<double>(r * r - dy * dy)));
            SDL_RenderDrawLine(ren_, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    } else {
        const int segs = std::max(24, r * 2);
        for (int i = 0; i < segs; ++i) {
            double a0 = (2.0 * 3.1415926535 * i) / segs;
            double a1 = (2.0 * 3.1415926535 * (i + 1)) / segs;
            SDL_RenderDrawLine(ren_,
                               cx + static_cast<int>(std::cos(a0) * r),
                               cy + static_cast<int>(std::sin(a0) * r),
                               cx + static_cast<int>(std::cos(a1) * r),
                               cy + static_cast<int>(std::sin(a1) * r));
        }
    }
}

void ScarabRenderer::drawLineThick(int x1, int y1, int x2, int y2, int thickness, ColorRGB c, uint8_t alpha) {
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    setColor(c, alpha);
    int half = thickness / 2;
    for (int ox = -half; ox <= half; ++ox) {
        for (int oy = -half; oy <= half; ++oy) {
            SDL_RenderDrawLine(ren_, x1 + ox, y1 + oy, x2 + ox, y2 + oy);
        }
    }
}

int ScarabRenderer::measureText(const FontAtlas* font, const std::string& text) const {
    if (!font || !font->tex) return 0;
    float x = 0.0f, y = 0.0f;
    for (unsigned char ch : text) {
        if (ch < 32 || ch >= 128) continue;
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(font->cdata, font->atlasW, font->atlasH, ch - 32, &x, &y, &q, 1);
    }
    return static_cast<int>(x);
}

void ScarabRenderer::drawText(const FontAtlas* font, const std::string& text, int x, int y, ColorRGB c, uint8_t alpha) {
    if (!font || !font->tex || text.empty()) return;
    SDL_SetTextureColorMod(font->tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(font->tex, alpha);

    float fx = static_cast<float>(x);
    float fy = static_cast<float>(y) + font->pixelHeight * 0.82f;
    for (unsigned char ch : text) {
        if (ch < 32 || ch >= 128) continue;
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(font->cdata, font->atlasW, font->atlasH, ch - 32, &fx, &fy, &q, 1);
        SDL_Rect src{
            static_cast<int>(q.s0 * font->atlasW),
            static_cast<int>(q.t0 * font->atlasH),
            static_cast<int>((q.s1 - q.s0) * font->atlasW),
            static_cast<int>((q.t1 - q.t0) * font->atlasH)
        };
        SDL_Rect dst{
            static_cast<int>(q.x0),
            static_cast<int>(q.y0),
            static_cast<int>(q.x1 - q.x0),
            static_cast<int>(q.y1 - q.y0)
        };
        SDL_RenderCopy(ren_, font->tex, &src, &dst);
    }
}

void ScarabRenderer::drawTextCentered(const FontAtlas* font, const std::string& text, int cx, int y, ColorRGB c, uint8_t alpha) {
    int tw = measureText(font, text);
    drawText(font, text, cx - tw / 2, y, c, alpha);
}

void ScarabRenderer::drawTextClipped(const FontAtlas* font, const std::string& text, int x, int y, int maxW, ColorRGB c, uint8_t alpha) {
    if (!font || text.empty()) return;
    if (measureText(font, text) <= maxW) {
        drawText(font, text, x, y, c, alpha);
        return;
    }
    std::string trimmed = text;
    while (trimmed.size() > 3 && measureText(font, trimmed + "...") > maxW) {
        trimmed.pop_back();
    }
    drawText(font, trimmed + "...", x, y, c, alpha);
}

void ScarabRenderer::drawTextWrapped(const FontAtlas* font, const std::string& text, int x, int y, int maxW, int maxLines, int lineH, ColorRGB c, uint8_t alpha) {
    if (!font || text.empty()) return;
    std::istringstream iss(text);
    std::string word, line;
    int lineIdx = 0;
    while (iss >> word) {
        std::string candidate = line.empty() ? word : (line + " " + word);
        if (measureText(font, candidate) > maxW && !line.empty()) {
            drawText(font, line, x, y + lineIdx * lineH, c, alpha);
            lineIdx++;
            if (lineIdx >= maxLines) return;
            line = word;
        } else {
            line = candidate;
        }
    }
    if (!line.empty() && lineIdx < maxLines) {
        drawTextClipped(font, line, x, y + lineIdx * lineH, maxW, c, alpha);
    }
}

void ScarabRenderer::drawScarabLogo(int x, int y, int size) {
    int cx = x + size / 2;
    int cy = y + size / 2;
    int rOuter = static_cast<int>(size * 0.48f);
    int rRing  = static_cast<int>(size * 0.44f);

    // 1. Outer Glow Ring (ported from ScarabFrontendIcon in UIComponents.kt)
    drawCircle(cx, cy, rOuter, kNeonPurple, 38, true);
    drawCircle(cx, cy, rRing, kNeonPurple, 240, false);
    drawCircle(cx, cy, rRing - 1, kNeonPurple, 180, false);

    // 2. Scarab Carapace oval body
    int bw = static_cast<int>(size * 0.25f);
    int bh = static_cast<int>(size * 0.30f);
    int by = cy + static_cast<int>(size * 0.05f);
    for (int dy = -bh; dy <= bh; ++dy) {
        double norm = static_cast<double>(dy) / bh;
        int dx = static_cast<int>(bw * std::sqrt(std::max(0.0, 1.0 - norm * norm)));
        fillRect(cx - dx, by + dy, dx * 2, 1, kSurface, 255);
    }
    // Carapace outline
    const int steps = 40;
    for (int i = 0; i < steps; ++i) {
        double a0 = (2.0 * 3.1415926535 * i) / steps;
        double a1 = (2.0 * 3.1415926535 * (i + 1)) / steps;
        drawLineThick(cx + static_cast<int>(std::cos(a0) * bw), by + static_cast<int>(std::sin(a0) * bh),
                      cx + static_cast<int>(std::cos(a1) * bw), by + static_cast<int>(std::sin(a1) * bh),
                      2, kNeonPurple, 255);
    }

    // 3. Cybernetic Horns
    drawLineThick(x + static_cast<int>(size * 0.42f), y + static_cast<int>(size * 0.24f),
                  x + static_cast<int>(size * 0.36f), y + static_cast<int>(size * 0.11f), 2, kNeonPurple, 255);
    drawLineThick(x + static_cast<int>(size * 0.36f), y + static_cast<int>(size * 0.11f),
                  x + static_cast<int>(size * 0.45f), y + static_cast<int>(size * 0.07f), 2, kNeonPurple, 255);
    drawLineThick(x + static_cast<int>(size * 0.58f), y + static_cast<int>(size * 0.24f),
                  x + static_cast<int>(size * 0.64f), y + static_cast<int>(size * 0.11f), 2, kNeonPurple, 255);
    drawLineThick(x + static_cast<int>(size * 0.64f), y + static_cast<int>(size * 0.11f),
                  x + static_cast<int>(size * 0.55f), y + static_cast<int>(size * 0.07f), 2, kNeonPurple, 255);

    // 4. Robotic Micro Legs (left & right)
    drawLineThick(x + static_cast<int>(size * 0.28f), y + static_cast<int>(size * 0.42f),
                  x + static_cast<int>(size * 0.13f), y + static_cast<int>(size * 0.34f), 2, kNeonPurple, 230);
    drawLineThick(x + static_cast<int>(size * 0.25f), y + static_cast<int>(size * 0.56f),
                  x + static_cast<int>(size * 0.11f), y + static_cast<int>(size * 0.56f), 2, kNeonPurple, 230);
    drawLineThick(x + static_cast<int>(size * 0.29f), y + static_cast<int>(size * 0.70f),
                  x + static_cast<int>(size * 0.15f), y + static_cast<int>(size * 0.76f), 2, kNeonPurple, 230);

    drawLineThick(x + static_cast<int>(size * 0.72f), y + static_cast<int>(size * 0.42f),
                  x + static_cast<int>(size * 0.87f), y + static_cast<int>(size * 0.34f), 2, kNeonPurple, 230);
    drawLineThick(x + static_cast<int>(size * 0.75f), y + static_cast<int>(size * 0.56f),
                  x + static_cast<int>(size * 0.89f), y + static_cast<int>(size * 0.56f), 2, kNeonPurple, 230);
    drawLineThick(x + static_cast<int>(size * 0.71f), y + static_cast<int>(size * 0.70f),
                  x + static_cast<int>(size * 0.85f), y + static_cast<int>(size * 0.76f), 2, kNeonPurple, 230);

    // 5. Intertwined D-Pad silhouette on the carapace
    int dSize = static_cast<int>(size * 0.28f);
    int dThick = std::max(4, static_cast<int>(size * 0.085f));
    fillRect(cx - dSize / 2, by - dThick / 2, dSize, dThick, kNeonPurple, 255);
    fillRect(cx - dThick / 2, by - dSize / 2, dThick, dSize, kNeonPurple, 255);
    drawCircle(cx, by, std::max(3, dThick / 2), kSurface, 255, true);
    drawCircle(cx, by, std::max(3, dThick / 2), kNeonPurple, 255, false);
}

SDL_Texture* ScarabRenderer::loadImageCached(const std::string& path) {
    if (path.empty()) return nullptr;
    auto it = imageCache_.find(path);
    if (it != imageCache_.end()) return it->second;

    int iw = 0, ih = 0, ch = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &iw, &ih, &ch, 4);
    SDL_Texture* tex = nullptr;
    if (pixels) {
        SDL_Surface* surf = SDL_CreateRGBSurfaceFrom(
            pixels, iw, ih, 32, iw * 4,
            0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0xFF000000u);
        if (surf) {
            tex = SDL_CreateTextureFromSurface(ren_, surf);
            SDL_FreeSurface(surf);
        }
        stbi_image_free(pixels);
    }
    imageCache_[path] = tex;
    return tex;
}

void ScarabRenderer::drawStylizedCartridge(int x, int y, int w, int h, const RomEntry& rom, ColorRGB sig) {
    // Ported from StylizedCartridge in UIComponents.kt
    fillRect(x, y, w, h, {14, 14, 18}, 255);
    drawBorder(x, y, w, h, 2, sig, 170);

    // Signature header strip
    int hdrH = static_cast<int>(h * 0.24f);
    fillRect(x + 2, y + 2, w - 4, hdrH, sig, 235);

    // Holographic label block
    int lblX = x + static_cast<int>(w * 0.08f);
    int lblY = y + static_cast<int>(h * 0.12f);
    int lblW = static_cast<int>(w * 0.84f);
    int lblH = static_cast<int>(h * 0.26f);
    fillRect(lblX, lblY, lblW, lblH, {26, 26, 34}, 245);
    drawBorder(lblX, lblY, lblW, lblH, 1, sig, 160);

    drawText(fontSmall_.get(), "SCARAB ROM NODE", lblX + 12, lblY + 6, sig, 255);
    drawTextClipped(fontSmall_.get(), rom.fileName, lblX + 12, lblY + 26, lblW - 24, kWhite, 220);

    // Decorative cartridge grip grooves
    int numGrips = 8;
    int gripW = 12;
    int gap = 18;
    int totalW = numGrips * gripW + (numGrips - 1) * gap;
    int gx0 = x + (w - totalW) / 2;
    int gy = y + static_cast<int>(h * 0.46f);
    int gh = static_cast<int>(h * 0.42f);
    for (int i = 0; i < numGrips; ++i) {
        fillRect(gx0 + i * (gripW + gap), gy, gripW, gh, {8, 8, 12}, 255);
        drawBorder(gx0 + i * (gripW + gap), gy, gripW, gh, 1, sig, 65);
    }
}

void ScarabRenderer::drawTopHud(const UIState& ui, const HardwareStatus& hw, ColorRGB accent) {
    // Top bar container
    fillRect(0, 0, w_, 92, kPitchBlack, 240);
    fillRect(0, 91, w_, 1, accent, 90);

    // Left: Scarab Vector Logo + Branding
    drawScarabLogo(28, 16, 60);
    drawText(fontTitle_.get(), "SCARAB OS", 102, 18, kWhite, 255);
    drawText(fontSmall_.get(), hw.deviceModel + "  //  " + hw.socName, 102, 52, accent, 235);

    // Right: Telemetry Pills (Power Profile, Refresh Rate, Temp, Battery, Clock)
    int rx = w_ - 28;
    auto drawPill = [&](const std::string& label, ColorRGB bg, ColorRGB fg, ColorRGB border) {
        int tw = measureText(fontSmall_.get(), label);
        int pw = tw + 22;
        int ph = 32;
        rx -= pw;
        fillRect(rx, 30, pw, ph, bg, 235);
        drawBorder(rx, 30, pw, ph, 1, border, 180);
        drawText(fontSmall_.get(), label, rx + 11, 38, fg, 255);
        rx -= 10;
    };

    // Clock
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    localtime_r(&now, &tmBuf);
    char timeStr[16];
    std::strftime(timeStr, sizeof(timeStr), "%H:%M", &tmBuf);
    drawPill(timeStr, {20, 20, 26}, kWhite, kBorderDim);

    // Battery
    std::string batLabel = std::to_string(hw.batteryPercent) + "%" + (hw.batteryCharging ? " +" : "");
    ColorRGB batCol = hw.batteryPercent > 25 ? kGreenOk : kAlertRed;
    drawPill("BAT " + batLabel, {18, 32, 26}, batCol, batCol);

    // Refresh Rate + Temp
    drawPill(std::to_string(hw.refreshHz) + "Hz | " + std::to_string(hw.tempCelsius) + "C",
             {24, 18, 36}, accent, accent);

    // Power Profile
    drawPill(HardwareController::powerProfileName(hw.powerProfile), {22, 22, 30}, kWhite, kBorderDim);

    // Gamepad indicator
    drawPill(hw.gamepadConnected ? "PAD ON" : "KB/TOUCH",
             hw.gamepadConnected ? ColorRGB{20, 48, 36} : ColorRGB{34, 34, 40},
             hw.gamepadConnected ? kGreenOk : kTextDim,
             hw.gamepadConnected ? kGreenOk : kBorderDim);
}

void ScarabRenderer::drawFooterHint(int& x, int y, const std::string& key, const std::string& label, ColorRGB accent) {
    int kw = measureText(fontSmall_.get(), key) + 14;
    fillRect(x, y, kw, 26, {24, 20, 32}, 255);
    drawBorder(x, y, kw, 26, 1, accent, 150);
    drawText(fontSmall_.get(), key, x + 7, y + 5, accent, 255);
    x += kw + 8;

    drawText(fontSmall_.get(), label, x, y + 5, kTextDim, 230);
    x += measureText(fontSmall_.get(), label) + 22;
}

void ScarabRenderer::drawCarouselScreen(const UIState& ui,
                                        const std::vector<GameSystem>& systems,
                                        const std::map<std::string, std::vector<RomEntry>>& romsBySystem,
                                        const HardwareStatus& hw) {
    if (systems.empty()) return;
    const GameSystem& cur = systems[ui.highlightedSystem];

    // Subtle AMOLED radial/vertical top glow (can be pure black if amoledPureBlack)
    if (!hw.amoledPureBlack) {
        fillGradientV(0, 92, w_, h_ - 92, cur.bgGradStart, kPitchBlack, 120);
    } else {
        fillRect(0, 92, w_, h_ - 92, kPitchBlack, 255);
        // Ultra-subtle ambient horizon stripe for AMOLED depth without losing true black
        fillGradientV(0, 92, w_, 140, cur.bgGradStart, kPitchBlack, 95);
    }

    drawTopHud(ui, hw, cur.signatureColor);

    // Section Label
    drawTextCentered(fontSmall_.get(), "SELECT SECTOR CONSOLE  //  " + cur.generation,
                     w_ / 2, 138, kTextDim, 210);

    // Horizontal Carousel Cards
    const int cardBaseW = 340;
    const int cardBaseH = 228;
    const int cardSpacing = 380;
    const int centerY = 340;

    for (int i = 0; i < static_cast<int>(systems.size()); ++i) {
        float offset = static_cast<float>(i) - ui.carouselAnimIndex;
        if (std::fabs(offset) > 2.6f) continue;

        bool focused = (i == ui.highlightedSystem);
        float scale = focused ? 1.12f : std::max(0.84f, 0.96f - std::fabs(offset) * 0.08f);
        int cw = static_cast<int>(cardBaseW * scale);
        int ch = static_cast<int>(cardBaseH * scale);
        int cx = w_ / 2 + static_cast<int>(offset * cardSpacing) - cw / 2;
        int cy = centerY - ch / 2;

        const auto& s = systems[i];
        uint8_t alpha = focused ? 255 : 165;

        // Card background gradient
        fillGradientV(cx, cy, cw, ch, s.bgGradStart, s.bgGradEnd, alpha);

        // Focus outer glow + crisp border
        if (focused) {
            drawBorder(cx - 4, cy - 4, cw + 8, ch + 8, 2, s.signatureColor, 90);
            drawBorder(cx, cy, cw, ch, 3, s.signatureColor, 255);
        } else {
            drawBorder(cx, cy, cw, ch, 1, kBorderDim, 180);
        }

        // Top accent bar inside card
        fillRect(cx + 3, cy + 3, cw - 6, 6, s.signatureColor, focused ? 255 : 130);

        // Generation badge & release year
        drawText(fontSmall_.get(), s.generation, cx + 20, cy + 22, s.signatureColor, alpha);
        int yw = measureText(fontSmall_.get(), s.releaseYear);
        drawText(fontSmall_.get(), s.releaseYear, cx + cw - yw - 20, cy + 22, kTextDim, alpha);

        // Big System Logo Text
        drawTextClipped(focused ? fontTitle_.get() : fontBody_.get(), s.shortLogo,
                        cx + 20, cy + ch / 2 - 26, cw - 40, kWhite, alpha);
        drawTextClipped(fontSmall_.get(), s.manufacturer,
                        cx + 20, cy + ch / 2 + 12, cw - 40, kTextDim, alpha);

        // Bottom info row: ROM count & Active Emulator
        auto it = romsBySystem.find(s.tag);
        int count = (it != romsBySystem.end()) ? static_cast<int>(it->second.size()) : 0;
        std::string countStr = std::to_string(count) + (count == 1 ? " TITLE" : " TITLES");
        const auto& emu = s.emulators[std::clamp(s.selectedEmulatorIdx, 0, static_cast<int>(s.emulators.size()) - 1)];

        fillRect(cx + 14, cy + ch - 46, cw - 28, 32, {10, 10, 14}, 210);
        drawText(fontSmall_.get(), countStr, cx + 22, cy + ch - 39, kWhite, alpha);
        int ew = measureText(fontSmall_.get(), emu.badge);
        drawText(fontSmall_.get(), emu.badge, cx + cw - ew - 22, cy + ch - 39, s.signatureColor, alpha);
    }

    // Center Details Panel below Carousel
    int detailY = 515;
    drawTextCentered(fontHero_.get(), cur.name, w_ / 2, detailY, kWhite, 255);
    drawTextCentered(fontSmall_.get(),
                     "RELEASE: " + cur.releaseYear + "  |  MANUFACTURER: " + cur.manufacturer +
                     "  |  FOLDER: /storage/roms/" + cur.romFolder,
                     w_ / 2, detailY + 52, kTextDim, 220);

    // Active Modern Emulator Showcase Box
    const auto& activeEmu = cur.emulators[std::clamp(cur.selectedEmulatorIdx, 0, static_cast<int>(cur.emulators.size()) - 1)];
    int boxW = 680;
    int boxH = 128;
    int boxX = (w_ - boxW) / 2;
    int boxY = detailY + 95;
    fillRect(boxX, boxY, boxW, boxH, kSurface, 245);
    drawBorder(boxX, boxY, boxW, boxH, 2, cur.signatureColor, 180);

    drawText(fontSmall_.get(), "ACTIVE MODERN EMULATOR ENGINE", boxX + 24, boxY + 18, cur.signatureColor, 255);
    drawText(fontTitle_.get(), activeEmu.displayName, boxX + 24, boxY + 46, kWhite, 255);

    std::string statusLine = ui.totalScannedRoms > 0
        ? ("STORAGE LINKED | " + std::to_string(ui.totalScannedRoms) + " PHYSICAL ROMS DETECTED")
        : "READY FOR ROMS | DROP GAMES IN /storage/roms/" + cur.romFolder + " (DEMO SHOWCASE ACTIVE)";
    drawTextClipped(fontSmall_.get(), statusLine, boxX + 24, boxY + 90, boxW - 48, kTextDim, 220);

    // System index dots
    int dotTotal = static_cast<int>(systems.size());
    int dotStep = 18;
    int dotsStartX = w_ / 2 - (dotTotal * dotStep) / 2;
    int dotY = h_ - 96;
    for (int i = 0; i < dotTotal; ++i) {
        bool act = (i == ui.highlightedSystem);
        fillRect(dotsStartX + i * dotStep, dotY, act ? 14 : 6, 6,
                 act ? cur.signatureColor : kBorderDim, act ? 255 : 180);
    }

    // Footer HUD
    fillRect(0, h_ - 62, w_, 62, {8, 8, 10}, 245);
    fillRect(0, h_ - 62, w_, 1, kBorderDim, 160);
    int fx = 30;
    drawFooterHint(fx, h_ - 44, "A", "OPEN CATALOG", cur.signatureColor);
    drawFooterHint(fx, h_ - 44, "L1/R1", "JUMP 4", cur.signatureColor);
    drawFooterHint(fx, h_ - 44, "SELECT", "SWITCH EMU", cur.signatureColor);
    drawFooterHint(fx, h_ - 44, "X", "RESCAN ROMS", cur.signatureColor);
    drawFooterHint(fx, h_ - 44, "START / M1", "RP NOVA MENU", cur.signatureColor);
}

void ScarabRenderer::drawGameListScreen(const UIState& ui,
                                        const GameSystem& sys,
                                        const std::vector<RomEntry>& games,
                                        const HardwareStatus& hw) {
    fillRect(0, 92, w_, h_ - 92, kPitchBlack, 255);
    drawTopHud(ui, hw, sys.signatureColor);

    const int leftW = static_cast<int>(w_ * 0.56f);
    const int contentY = 108;
    const int contentH = h_ - 178;

    // Left Header: System Name + Sort Mode + Count
    drawText(fontTitle_.get(), "<  " + sys.name, 30, contentY, sys.signatureColor, 255);

    const char* sortName = "A-Z";
    switch (ui.sortOrder) {
        case SortOrder::AlphabeticalAsc: sortName = "SORT: A-Z"; break;
        case SortOrder::AlphabeticalDesc: sortName = "SORT: Z-A"; break;
        case SortOrder::FavoritesFirst: sortName = "SORT: FAVORITES"; break;
        case SortOrder::PlayCountDesc: sortName = "SORT: MOST PLAYED"; break;
        case SortOrder::ReleaseYearDesc: sortName = "SORT: NEWEST"; break;
    }
    int sw = measureText(fontSmall_.get(), sortName);
    drawText(fontSmall_.get(), sortName, leftW - sw - 24, contentY + 8, kTextDim, 230);

    // Left Game List
    int listY = contentY + 48;
    int listH = contentH - 54;
    int rowH = 74;
    int rowGap = 10;

    if (games.empty()) {
        fillRect(30, listY + 40, leftW - 54, 160, kSurface, 240);
        drawBorder(30, listY + 40, leftW - 54, 160, 1, kBorderDim, 200);
        drawTextCentered(fontBody_.get(), "EMPTY SECTOR", 30 + (leftW - 54) / 2, listY + 86, kTextDim, 220);
        drawTextCentered(fontSmall_.get(), "Copy ROMs to /storage/roms/" + sys.romFolder + " and press (X)",
                         30 + (leftW - 54) / 2, listY + 122, kTextDim, 180);
    } else {
        int visibleRows = std::max(1, listH / (rowH + rowGap));
        int scrollStart = std::max(0, ui.focusedGame - visibleRows / 2);
        if (scrollStart + visibleRows > static_cast<int>(games.size())) {
            scrollStart = std::max(0, static_cast<int>(games.size()) - visibleRows);
        }

        for (int i = scrollStart; i < std::min(static_cast<int>(games.size()), scrollStart + visibleRows); ++i) {
            const auto& g = games[i];
            bool focused = (i == ui.focusedGame);
            int ry = listY + (i - scrollStart) * (rowH + rowGap);
            int rx = 30;
            int rw = leftW - 54;

            fillRect(rx, ry, rw, rowH, focused ? kSurfaceAlt : kSurface, 250);
            drawBorder(rx, ry, rw, rowH, focused ? 2 : 1, focused ? sys.signatureColor : kBorderDim, focused ? 255 : 180);

            // Left icon badge
            fillRect(rx + 12, ry + 13, 48, 48, sys.signatureColor, focused ? 65 : 35);
            drawBorder(rx + 12, ry + 13, 48, 48, 1, sys.signatureColor, focused ? 220 : 110);
            drawTextCentered(fontBody_.get(), g.isFavorite ? "*" : ">", rx + 36, ry + 24,
                             g.isFavorite ? kGoldStar : sys.signatureColor, 255);

            // Title & Genre
            drawTextClipped(fontBody_.get(), g.title, rx + 74, ry + 13, rw - 170, kWhite, 255);
            drawTextClipped(fontSmall_.get(), g.genre + (g.isDemo ? "  [DEMO]" : ""),
                            rx + 74, ry + 42, rw - 170, kTextDim, 210);

            // Year on right
            int yw = measureText(fontSmall_.get(), g.releaseYear);
            drawText(fontSmall_.get(), g.releaseYear, rx + rw - yw - 18, ry + 27,
                     focused ? sys.signatureColor : kTextDim, 235);
        }
    }

    // Right Metadata Inspector Panel
    int px = leftW + 4;
    int py = 92;
    int pw = w_ - px;
    int ph = h_ - 154;
    fillRect(px, py, pw, ph, {12, 12, 16}, 255);
    fillRect(px, py, 2, ph, sys.signatureColor, 110);

    if (!games.empty() && ui.focusedGame >= 0 && ui.focusedGame < static_cast<int>(games.size())) {
        const auto& g = games[ui.focusedGame];
        const auto& emu = EmulatorLauncher::resolveEmulator(sys, g);
        int ix = px + 28;
        int iw = pw - 56;
        int iy = py + 24;

        drawTextClipped(fontTitle_.get(), g.title, ix, iy, iw, kWhite, 255);
        drawText(fontSmall_.get(), g.genre + "  |  " + emu.displayName, ix, iy + 36, sys.signatureColor, 240);

        // Boxart OR Stylized Cartridge
        int artY = iy + 68;
        int artH = 210;
        SDL_Texture* art = loadImageCached(g.boxArtPath);
        if (art) {
            fillRect(ix, artY, iw, artH, {6, 6, 8}, 255);
            drawBorder(ix, artY, iw, artH, 2, sys.signatureColor, 160);
            int tw = 0, th = 0;
            SDL_QueryTexture(art, nullptr, nullptr, &tw, &th);
            float scale = std::min(static_cast<float>(iw - 12) / std::max(1, tw),
                                   static_cast<float>(artH - 12) / std::max(1, th));
            int dw = static_cast<int>(tw * scale);
            int dh = static_cast<int>(th * scale);
            SDL_Rect dst{ix + (iw - dw) / 2, artY + (artH - dh) / 2, dw, dh};
            SDL_RenderCopy(ren_, art, nullptr, &dst);
        } else {
            drawStylizedCartridge(ix, artY, iw, artH, g, sys.signatureColor);
        }

        // Metadata table
        int my = artY + artH + 22;
        auto drawMetaRow = [&](const std::string& k, const std::string& v, ColorRGB valCol = kWhite) {
            drawText(fontSmall_.get(), k, ix, my, kTextDim, 190);
            int vw = measureText(fontSmall_.get(), v);
            drawTextClipped(fontSmall_.get(), v, ix + std::max(140, iw - vw), my, iw - 140, valCol, 240);
            my += 28;
        };
        drawMetaRow("DEVELOPER", g.developer);
        drawMetaRow("PUBLISHER", g.publisher);
        drawMetaRow("RELEASE YEAR", g.releaseYear);
        drawMetaRow("PLAY COUNT", std::to_string(g.playCount));
        drawMetaRow("FAVORITE (Y)", g.isFavorite ? "YES *" : "NO", g.isFavorite ? kGoldStar : kTextDim);
        drawMetaRow("EMULATOR", emu.displayName, sys.signatureColor);

        // Description
        my += 8;
        drawTextWrapped(fontSmall_.get(), g.description, ix, my, iw, 5, 22, kWhite, 185);

        // Launch button
        int btnY = py + ph - 74;
        fillRect(ix, btnY, iw, 52, sys.signatureColor, 245);
        drawBorder(ix, btnY, iw, 52, 2, kWhite, 90);
        drawTextCentered(fontBody_.get(), "RUN SECTOR GAME  (A)", ix + iw / 2, btnY + 14, kWhite, 255);
    }

    // Footer HUD
    fillRect(0, h_ - 62, w_, 62, {8, 8, 10}, 245);
    fillRect(0, h_ - 62, w_, 1, kBorderDim, 160);
    int fx = 30;
    drawFooterHint(fx, h_ - 44, "A", "LAUNCH", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, "B", "CONSOLES", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, "Y", "FAVORITE", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, "L3/L", "SORT", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, "SELECT", "EMU CORE", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, "START/M1", "RP NOVA MENU", sys.signatureColor);
}

void ScarabRenderer::drawQuickMenu(const UIState& ui, const GameSystem& sys, const HardwareStatus& hw) {
    // Dim backdrop
    fillRect(0, 0, w_, h_, kPitchBlack, 185);

    int mw = 680;
    int mh = 680;
    int mx = (w_ - mw) / 2;
    int my = (h_ - mh) / 2;

    fillRect(mx, my, mw, mh, {14, 12, 20}, 252);
    drawBorder(mx, my, mw, mh, 2, kNeonPurple, 255);
    fillRect(mx, my, mw, 6, kNeonPurple, 255);

    drawText(fontTitle_.get(), "RETROID POCKET NOVA // QUICK MENU", mx + 28, my + 22, kWhite, 255);
    drawText(fontSmall_.get(), "SM8550 Hardware Tuning | Active Emulators | ScarabOS", mx + 28, my + 58, kNeonPurple, 230);

    const auto& emu = sys.emulators[std::clamp(sys.selectedEmulatorIdx, 0, static_cast<int>(sys.emulators.size()) - 1)];

    std::vector<std::pair<std::string, std::string>> items = {
        {"SM8550 Power Profile", HardwareController::powerProfileName(hw.powerProfile)},
        {"AMOLED Refresh Rate", std::to_string(hw.refreshHz) + " Hz (4:3 1280x960)"},
        {"Active Cooling Fan", HardwareController::fanProfileName(hw.fanProfile)},
        {"Display Brightness", std::to_string(hw.brightnessPercent) + " %"},
        {"Audio Volume", std::to_string(hw.volumePercent) + " %"},
        {"Emulator (" + sys.shortLogo + ")", emu.displayName},
        {"AMOLED Pure Black Mode", hw.amoledPureBlack ? "PURE #000000 ON" : "AMBIENT GLOW"},
        {"Rescan /storage/roms", "REFRESH LIBRARY"},
        {"Switch to EmulationStation", "FALLBACK UI"},
        {"Sleep (SM8550 Deep Suspend)", "SUSPEND NOW"},
        {"Reboot / Power Off", "LEFT=REBOOT | RIGHT=OFF"}
    };

    int iy = my + 102;
    int rowH = 44;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        bool sel = (i == ui.quickMenuIndex);
        fillRect(mx + 22, iy, mw - 44, rowH, sel ? kSurfaceAlt : ColorRGB{18, 18, 24}, 250);
        drawBorder(mx + 22, iy, mw - 44, rowH, sel ? 2 : 1, sel ? kNeonPurple : kBorderDim, sel ? 255 : 140);

        drawText(fontBody_.get(), items[i].first, mx + 38, iy + 10, kWhite, 255);
        int vw = measureText(fontSmall_.get(), items[i].second);
        drawText(fontSmall_.get(), items[i].second, mx + mw - vw - 40, iy + 13,
                 sel ? kNeonPurple : kTextDim, 255);
        iy += rowH + 6;
    }

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Select  |  LEFT/RIGHT or A: Change/Execute  |  B/START: Close",
                     w_ / 2, my + mh - 34, kTextDim, 220);
}

void ScarabRenderer::drawToast(const UIState& ui) {
    if (ui.toastText.empty() || SDL_GetTicks() > ui.toastExpireTick) return;
    int tw = measureText(fontSmall_.get(), ui.toastText);
    int pw = std::min(w_ - 80, tw + 44);
    int px = (w_ - pw) / 2;
    int py = h_ - 118;
    fillRect(px, py, pw, 40, {22, 14, 38}, 245);
    drawBorder(px, py, pw, 40, 2, kNeonPurple, 255);
    drawTextCentered(fontSmall_.get(), ui.toastText, w_ / 2, py + 11, kWhite, 255);
}

void ScarabRenderer::render(const UIState& ui,
                            const std::vector<GameSystem>& systems,
                            const std::map<std::string, std::vector<RomEntry>>& romsBySystem,
                            const std::vector<RomEntry>& activeGames,
                            const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 255);

    if (ui.screen == ScreenMode::SystemCarousel) {
        drawCarouselScreen(ui, systems, romsBySystem, hw);
    } else if (!systems.empty()) {
        drawGameListScreen(ui, systems[ui.highlightedSystem], activeGames, hw);
    }

    if (ui.quickMenuOpen && !systems.empty()) {
        drawQuickMenu(ui, systems[ui.highlightedSystem], hw);
    }

    drawToast(ui);
    SDL_RenderPresent(ren_);
}

bool ScarabRenderer::saveScreenshotBMP(const std::string& path) {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, w_, h_, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return false;
    if (SDL_RenderReadPixels(ren_, nullptr, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) != 0) {
        SDL_FreeSurface(surf);
        return false;
    }
    int rc = SDL_SaveBMP(surf, path.c_str());
    SDL_FreeSurface(surf);
    return rc == 0;
}

} // namespace scarab
