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
#include <time.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace scarab {

namespace {
constexpr ColorRGB kPitchBlack  = {0, 0, 0};
constexpr ColorRGB kSurface     = {18, 18, 22};
constexpr ColorRGB kSurfaceAlt  = {28, 20, 42};
constexpr ColorRGB kBorderDim   = {44, 44, 52};
constexpr ColorRGB kNeonPurple  = {188, 98, 255};
constexpr ColorRGB kMagenta     = {255, 70, 221};
constexpr ColorRGB kCyberCyan   = {0, 229, 255};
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
        if (tex.texture) SDL_DestroyTexture(tex.texture);
    }
}

bool ScarabRenderer::loadFonts(int percent) {
    // Load high-res anti-aliased Scarab logo PNG if present
    const char* logoCandidates[] = {
        "/usr/share/scarab/scarab-logo.png",
        "/usr/local/share/scarab/scarab-logo.png",
        "assets/scarab-logo.png",
        "../assets/scarab-logo.png"
    };
    for (const char* lp : logoCandidates) {
        if (fs::exists(lp)) {
            logoTex_ = loadImageCached(lp);
            if (logoTex_) {
                auto path = fs::path(lp).parent_path() / "scarab-splash.png";
                if (fs::exists(path)) splashPath_ = path.string();
                SDL_SetTextureBlendMode(logoTex_, SDL_BLENDMODE_ADD);
#if SDL_VERSION_ATLEAST(2, 0, 12)
                SDL_SetTextureScaleMode(logoTex_, SDL_ScaleModeLinear);
#endif
                break;
            }
        }
    }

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
        if (fs::exists(p)) { chosen = p; break; }
    }
    if (chosen.empty()) return false;

    std::ifstream in(chosen, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    auto size = in.tellg();
    in.seekg(0, std::ios::beg);
    std::vector<unsigned char> data(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), size);

    const float scale = std::clamp(percent, 100, 120) / 100.f;
    fontSmall_ = buildFontAtlas(ren_, data, 15.0f * scale);
    fontBody_  = buildFontAtlas(ren_, data, 20.0f * scale);
    fontTitle_ = buildFontAtlas(ren_, data, 28.0f * (1.f + (scale - 1.f) / 2));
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
        const int segs = std::max(28, r * 2);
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
    if (logoTex_) {
        SDL_Rect dst{x, y, size, size};
        SDL_RenderCopy(ren_, logoTex_, nullptr, &dst);
        return;
    }
    // Crisp procedural fallback if PNG is absent
    int cx = x + size / 2;
    int cy = y + size / 2;
    drawCircle(cx, cy, static_cast<int>(size * 0.46f), kNeonPurple, 45, true);
    drawCircle(cx, cy, static_cast<int>(size * 0.44f), kNeonPurple, 255, false);
    int dSize = static_cast<int>(size * 0.34f);
    int dThick = std::max(4, static_cast<int>(size * 0.10f));
    fillRect(cx - dSize / 2, cy - dThick / 2, dSize, dThick, kNeonPurple, 255);
    fillRect(cx - dThick / 2, cy - dSize / 2, dThick, dSize, kNeonPurple, 255);
}

SDL_Texture* ScarabRenderer::loadImageCached(const std::string& path) {
    if (path.empty()) return nullptr;
    auto it = imageCache_.find(path);
    if (it != imageCache_.end()) {
        it->second.used = ++imageTick_;
        return it->second.texture;
    }

    int iw = 0, ih = 0, ch = 0;
    constexpr uint64_t budget = 128ull * 1024 * 1024;
    if (!stbi_info(path.c_str(), &iw, &ih, &ch) || iw <= 0 || ih <= 0 ||
        uint64_t(iw) * ih > 16ull * 1024 * 1024) return nullptr;
    const auto bytes = uint64_t(iw) * ih * 4;
    while (imageBytes_ + bytes > budget || imageCache_.size() >= 512) {
        auto oldest = imageCache_.end();
        for (auto candidate = imageCache_.begin(); candidate != imageCache_.end(); ++candidate) {
            if (candidate->second.texture == logoTex_) continue;
            if (oldest == imageCache_.end() || candidate->second.used < oldest->second.used)
                oldest = candidate;
        }
        if (oldest == imageCache_.end()) return nullptr;
        imageBytes_ -= oldest->second.bytes;
        SDL_DestroyTexture(oldest->second.texture);
        imageCache_.erase(oldest);
    }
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
    if (tex) {
        imageCache_[path] = {tex, bytes, ++imageTick_};
        imageBytes_ += bytes;
    }
    return tex;
}

void ScarabRenderer::drawStylizedCartridge(int x, int y, int w, int h, const RomEntry& rom, ColorRGB sig) {
    fillRect(x, y, w, h, {14, 14, 18}, 255);
    drawBorder(x, y, w, h, 2, sig, 170);

    int hdrH = static_cast<int>(h * 0.24f);
    fillRect(x + 2, y + 2, w - 4, hdrH, sig, 235);

    int lblX = x + static_cast<int>(w * 0.08f);
    int lblY = y + static_cast<int>(h * 0.12f);
    int lblW = static_cast<int>(w * 0.84f);
    int lblH = static_cast<int>(h * 0.26f);
    fillRect(lblX, lblY, lblW, lblH, {26, 26, 34}, 245);
    drawBorder(lblX, lblY, lblW, lblH, 1, sig, 160);

    drawText(fontSmall_.get(), "SCARAB ROM NODE", lblX + 12, lblY + 6, sig, 255);
    drawTextClipped(fontSmall_.get(), rom.fileName, lblX + 12, lblY + 26, lblW - 24, kWhite, 220);

    int numGrips = 8, gripW = 12, gap = 18;
    int totalW = numGrips * gripW + (numGrips - 1) * gap;
    int gx0 = x + (w - totalW) / 2;
    int gy = y + static_cast<int>(h * 0.46f);
    int gh = static_cast<int>(h * 0.42f);
    for (int i = 0; i < numGrips; ++i) {
        fillRect(gx0 + i * (gripW + gap), gy, gripW, gh, {8, 8, 12}, 255);
        drawBorder(gx0 + i * (gripW + gap), gy, gripW, gh, 1, sig, 65);
    }
}

// Linux boot time includes suspend, matching the RGB helper's /proc/uptime.
static uint64_t bootMillis() {
#ifdef CLOCK_BOOTTIME
    timespec ts{};
    if (clock_gettime(CLOCK_BOOTTIME, &ts) == 0)
        return uint64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
#endif
    return SDL_GetTicks();
}

void ScarabRenderer::drawIntro(uint32_t elapsed) {
    if (elapsed >= UIState::introMs || splashPath_.empty()) return;
    SDL_Texture* splash = loadImageCached(splashPath_);
    if (!splash) {
        splashPath_.clear();
        return;
    }
    const float t = elapsed / float(UIState::introMs);
    const float fade = std::clamp((1.f - t) / 0.31f, 0.f, 1.f);
    SDL_SetTextureBlendMode(splash, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaMod(splash, uint8_t(255 * fade * fade * (3 - 2 * fade)));
    SDL_RenderCopy(ren_, splash, nullptr, nullptr);

    // Two light trails orbit the emblem. Keep the original boot art stationary.
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_ADD);
    const float intensity = std::sin(t * 3.14159265f) * fade;
    for (int side : {-1, 1}) {
        const auto color = side == 1 ? kCyberCyan : kMagenta;
        for (int i = 0; i < 80; ++i) {
            float a = t*5.3f - i*0.019f;
            const float x = std::cos(a), y = std::sin(a);
            const int px = w_/2 + int(side * 238 * x);
            const int py = 378 + int(side * 220 * y);
            const float power = (1.f - i/80.f) * intensity;
            for (int r : {7, 3, 1}) {
                SDL_Rect spot{px-r,py-r,2*r+1,2*r+1};
                setColor(color, uint8_t((r == 1 ? 250 : r == 3 ? 54 : 10) * power));
                SDL_RenderFillRect(ren_, &spot);
            }
        }
        for (int i = 0; i < 42; ++i) {
            const int x = w_/2 + side * int(235 + 460*t*t + (i*71)%350);
            const int y = 378 + int(((i*79)%343 - 171) * (0.5f+t));
            setColor(color, uint8_t(intensity * (60 + (i*37)%155)));
            SDL_RenderDrawLine(ren_, x, y, x+side*(3+i%13), y);
        }
    }
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
}

// Sample a few shared curves in logical pixels. No per-frame texture allocations.
void ScarabRenderer::drawNeonFlow(int centerY, float phase) {
    constexpr int segments = 128;
    SDL_Point points[segments + 1];
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_ADD);
    for (int strand = 0; strand < 16; ++strand) {
        const float t = strand / 15.f;
        const ColorRGB color = t < 0.5f
            ? ColorRGB{uint8_t(255 - 180*t), uint8_t(46 + 50*t), 245}
            : ColorRGB{uint8_t(320 - 300*t), uint8_t(320*t - 70), 255};
        for (int j = 0; j <= segments; ++j) {
            const float x = float(j) / segments;
            const float y = 44.f * std::sin(8.f*x + phase + 1.8f*t)
                          + 26.f * std::sin(13.f*x - phase*0.75f - 2.f*t)
                          + (t - 0.5f) * 52.f;
            points[j] = {j*w_/segments, centerY + int(y)};
        }
        const bool edge = strand == 0 || strand == 15;
        setColor(color, edge ? 210 : 88);
        SDL_RenderDrawLines(ren_, points, segments+1);
        if (edge) {
            for (int dy : {-2, -1, 1, 2}) {
                for (auto& pt : points) pt.y += dy;
                setColor(color, std::abs(dy) == 1 ? 90 : 40);
                SDL_RenderDrawLines(ren_, points, segments+1);
                for (auto& pt : points) pt.y -= dy;
            }
        }
    }
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
}

void ScarabRenderer::drawTopHud(const UIState& ui, const HardwareStatus& hw, ColorRGB accent) {
    fillRect(0, 0, w_, 92, kPitchBlack, 240);
    for (int i = 0; i < 64; ++i) {
        float t = i / 63.f;
        fillRect(i*w_/64, 90, w_/64, 2,
                 {uint8_t(250-240*t), uint8_t(45+186*t), 255}, 190);
    }

    drawScarabLogo(24, 12, 68);
    drawText(fontTitle_.get(), "SCARAB OS", 104, 18, kWhite, 255);
    drawText(fontSmall_.get(), "RETROID POCKET NOVA", 104, 52, kCyberCyan, 235);

    int rx = w_ - 24;
    auto drawPill = [&](const std::string& label, ColorRGB bg, ColorRGB fg, ColorRGB border) {
        int tw = measureText(fontSmall_.get(), label);
        int pw = tw + 20;
        int ph = 32;
        rx -= pw;
        fillRect(rx, 30, pw, ph, bg, 235);
        drawBorder(rx, 30, pw, ph, 1, border, 180);
        drawText(fontSmall_.get(), label, rx + 10, 38, fg, 255);
        rx -= 8;
    };

    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    localtime_r(&now, &tmBuf);
    char timeStr[16];
    std::strftime(timeStr, sizeof(timeStr), "%H:%M", &tmBuf);
    drawPill(timeStr, {20, 20, 26}, kWhite, kBorderDim);

    std::string batLabel = hw.batteryPercent < 0 ? "--" : std::to_string(hw.batteryPercent) + "%" + (hw.batteryCharging ? "+" : "");
    ColorRGB batCol = hw.batteryPercent > 25 ? kGreenOk : kAlertRed;
    drawPill("BAT " + batLabel, {18, 32, 26}, batCol, batCol);

    drawPill(std::to_string(hw.refreshHz) + "Hz | " + (hw.tempCelsius < 0 ? "--" : std::to_string(hw.tempCelsius) + "C"),
             {24, 18, 36}, accent, accent);

    // Network / Airplane Mode live pill
    if (!hw.net.known) {
        drawPill("NET --", {22, 22, 30}, kTextDim, kBorderDim);
    } else if (hw.net.airplaneMode) {
        drawPill("AIRPLANE", {48, 28, 12}, kGoldStar, kGoldStar);
    } else if (!hw.net.activeSsid.empty()) {
        std::string s = hw.net.activeSsid;
        if (s.size() > 11) s = s.substr(0, 10) + ".";
        drawPill("WIFI " + s, {14, 34, 42}, kCyberCyan, kCyberCyan);
    } else if (hw.net.wifiEnabled) {
        drawPill("WIFI READY", {22, 22, 30}, kTextDim, kBorderDim);
    } else {
        drawPill("WIFI OFF", {30, 18, 22}, kAlertRed, kAlertRed);
    }

    drawPill(hw.gamepadConnected ? "PAD ON" : "KB/TOUCH",
             hw.gamepadConnected ? ColorRGB{20, 48, 36} : ColorRGB{34, 34, 40},
             hw.gamepadConnected ? kGreenOk : kTextDim,
             hw.gamepadConnected ? kGreenOk : kBorderDim);

    if (hw.update.staged) {
        drawPill("OTA READY", {18, 46, 30}, kGreenOk, kGreenOk);
    } else if (hw.update.updateAvailable) {
        drawPill("UPDATE!", {54, 38, 10}, kGoldStar, kGoldStar);
    }

    if (hw.webdropRunning) {
        drawPill("WEBDROP :8080", {14, 38, 46}, kCyberCyan, kCyberCyan);
    }
}

void ScarabRenderer::drawFooterHint(int& x, int y, const std::string& key, const std::string& label, ColorRGB accent) {
    int kw = measureText(fontSmall_.get(), key) + 14;
    fillRect(x, y, kw, 26, {24, 20, 32}, 255);
    drawBorder(x, y, kw, 26, 1, accent, 150);
    drawText(fontSmall_.get(), key, x + 7, y + 5, accent, 255);
    x += kw + 8;

    drawText(fontSmall_.get(), label, x, y + 5, kTextDim, 230);
    x += measureText(fontSmall_.get(), label) + 20;
}

void ScarabRenderer::drawCarouselScreen(const UIState& ui,
                                        const std::vector<GameSystem>& systems,
                                        const std::map<std::string, std::vector<RomEntry>>& romsBySystem,
                                        const HardwareStatus& hw) {
    if (systems.empty()) return;
    const GameSystem& cur = systems[ui.highlightedSystem];

    const bool neon = !hw.amoledPureBlack;
    const float phase = (bootMillis() % 48000u) * (6.2831853f / 12000.f);
    fillRect(0, 92, w_, h_-92, kPitchBlack, 255);
    if (neon) {
        fillGradientV(0, 92, w_, 320, {27, 8, 54}, kPitchBlack, 160);
        drawNeonFlow(510, phase);
    }
    drawTopHud(ui, hw, kCyberCyan);
    drawTextCentered(fontSmall_.get(), "S Y S T E M S     /     " +
                     std::to_string(ui.highlightedSystem + 1) + "  OF  " + std::to_string(systems.size()),
                     w_ / 2, 137, kCyberCyan, 240);

    const int cardBaseW = 352, cardBaseH = 224, cardSpacing = 392, centerY = 324;
    for (int i = 0; i < static_cast<int>(systems.size()); ++i) {
        float offset = static_cast<float>(i) - ui.carouselAnimIndex;
        const float total = float(systems.size());
        offset -= std::round(offset / total) * total;
        if (std::fabs(offset) > 2.3f) continue;

        bool focused = (i == ui.highlightedSystem);
        float scale = focused ? 1.12f : std::max(0.84f, 0.96f - std::fabs(offset) * 0.08f);
        int cw = static_cast<int>(cardBaseW * scale);
        int ch = static_cast<int>(cardBaseH * scale);
        int cx = w_ / 2 + static_cast<int>(offset * cardSpacing) - cw / 2;
        int cy = centerY - ch / 2;

        const auto& s = systems[i];
        uint8_t alpha = focused ? 255 : 165;

        if (focused && neon) {
            for (int r = 2; r <= 18; r += 2)
                drawBorder(cx-r, cy-r, cw+2*r, ch+2*r, 2, kNeonPurple, 58-3*r);
        }
        fillGradientV(cx, cy, cw, ch, focused ? ColorRGB{57, 17, 90} : s.bgGradStart,
                      {9, 7, 17}, focused ? 255 : 195);
        drawBorder(cx, cy, cw, ch, focused ? 2 : 1, focused ? kNeonPurple : kBorderDim, 230);
        if (focused) {
            fillRect(cx, cy, 74, 4, kMagenta, 255);
            fillRect(cx + cw - 74, cy + ch - 4, 74, 4, kCyberCyan, 255);
            drawScarabLogo(cx + cw - 116, cy + ch/2 - 52, 96);
        }
        drawText(fontSmall_.get(), s.generation, cx + 20, cy + 22, focused ? kCyberCyan : kTextDim, alpha);
        int yw = measureText(fontSmall_.get(), s.releaseYear);
        drawText(fontSmall_.get(), s.releaseYear, cx + cw - yw - 20, cy + 22, kTextDim, alpha);

        drawTextClipped(focused ? fontTitle_.get() : fontBody_.get(), s.shortLogo,
                        cx + 20, cy + ch / 2 - 26, focused ? cw - 130 : cw - 40, kWhite, alpha);
        drawTextClipped(fontSmall_.get(), s.manufacturer,
                        cx + 20, cy + ch / 2 + 12, cw - 40, kTextDim, alpha);

        auto it = romsBySystem.find(s.tag);
        int count = (it != romsBySystem.end()) ? static_cast<int>(it->second.size()) : 0;
        std::string countStr = std::to_string(count) + (count == 1 ? " TITLE" : " TITLES");
        const auto& emu = s.emulators[std::clamp(s.selectedEmulatorIdx, 0, static_cast<int>(s.emulators.size()) - 1)];

        fillRect(cx + 14, cy + ch - 46, cw - 28, 32, {10, 10, 14}, 210);
        drawText(fontSmall_.get(), countStr, cx + 22, cy + ch - 39, kWhite, alpha);
        int ew = measureText(fontSmall_.get(), emu.badge);
        drawText(fontSmall_.get(), emu.badge, cx + cw - ew - 22, cy + ch - 39, focused ? kCyberCyan : kTextDim, alpha);
    }

    int detailY = 605;
    drawTextCentered(fontHero_.get(), cur.name, w_ / 2, detailY, kWhite, 255);
    drawTextCentered(fontSmall_.get(),
                     cur.manufacturer + "    /    " + cur.releaseYear + "    /    " + cur.generation,
                     w_ / 2, detailY + 52, kTextDim, 220);

    const auto& activeEmu = cur.emulators[std::clamp(cur.selectedEmulatorIdx, 0, static_cast<int>(cur.emulators.size()) - 1)];
    int boxW = 656, boxH = 112, boxX = (w_ - boxW) / 2, boxY = detailY + 86;
    fillRect(boxX, boxY, boxW, boxH, kSurface, 245);
    drawBorder(boxX, boxY, boxW, boxH, 1, kBorderDim, 200);
    fillRect(boxX, boxY, 4, boxH, kNeonPurple, 255);

    drawText(fontSmall_.get(), "ACTIVE EMULATOR", boxX + 24, boxY + 14, kCyberCyan, 255);
    drawText(fontTitle_.get(), activeEmu.displayName, boxX + 24, boxY + 36, kWhite, 255);

    std::string statusLine = (ui.demoModeActive ? "DEMO   /   " : "") +
        std::to_string(ui.totalScannedRoms) + (ui.totalScannedRoms == 1 ? " game" : " games") +
        " in library     |     /storage/roms/" + cur.romFolder;
    drawTextClipped(fontSmall_.get(), statusLine, boxX + 24, boxY + 78, boxW - 48, kTextDim, 220);

    int dotTotal = static_cast<int>(systems.size());
    int dotStep = 18;
    int dotsStartX = w_ / 2 - (dotTotal * dotStep) / 2;
    int dotY = h_ - 112;
    for (int i = 0; i < dotTotal; ++i) {
        bool act = (i == ui.highlightedSystem);
        fillRect(dotsStartX + i * dotStep, dotY, act ? 14 : 6, 6,
                 act ? kCyberCyan : kBorderDim, act ? 255 : 180);
    }

    fillRect(0, h_ - 62, w_, 62, {8, 8, 10}, 245);
    fillRect(0, h_ - 62, w_, 1, kBorderDim, 160);
    int fx = 30;
    drawFooterHint(fx, h_ - 44, ui.keyName(0), "OPEN", kCyberCyan);
    drawFooterHint(fx, h_ - 44, ui.keyName(4) + "/" + ui.keyName(5), "JUMP", kNeonPurple);
    drawFooterHint(fx, h_ - 44, ui.keyName(8), "EMULATOR", kCyberCyan);
    drawFooterHint(fx, h_ - 44, ui.keyName(2), "RESCAN", kNeonPurple);
    drawFooterHint(fx, h_ - 44, ui.keyName(7), neon ? "PURE BLACK" : "NEON FLOW", kCyberCyan);
    drawFooterHint(fx, h_ - 44, ui.keyName(9), "SETTINGS", kNeonPurple);
}

void ScarabRenderer::drawGameListScreen(const UIState& ui,
                                        const GameSystem& sys,
                                        const std::vector<RomEntry>& games,
                                        const HardwareStatus& hw) {
    fillRect(0, 92, w_, h_ - 92, kPitchBlack, 255);
    drawTopHud(ui, hw, kCyberCyan);

    const int leftW = static_cast<int>(w_ * 0.56f);
    const int contentY = 108, contentH = h_ - 178;

    drawText(fontTitle_.get(), "<  " + sys.name, 30, contentY, sys.signatureColor, 255);
    const char* sortName = "SORT: A-Z";
    switch (ui.sortOrder) {
        case SortOrder::AlphabeticalAsc: sortName = "SORT: A-Z"; break;
        case SortOrder::AlphabeticalDesc: sortName = "SORT: Z-A"; break;
        case SortOrder::FavoritesFirst: sortName = "SORT: FAVORITES"; break;
        case SortOrder::PlayCountDesc: sortName = "SORT: MOST PLAYED"; break;
        case SortOrder::ReleaseYearDesc: sortName = "SORT: NEWEST"; break;
    }
    int sw = measureText(fontSmall_.get(), sortName);
    drawText(fontSmall_.get(), sortName, leftW - sw - 24, contentY + 8, kTextDim, 230);

    int listY = contentY + 48, listH = contentH - 54, rowH = 74, rowGap = 10;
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
            int rx = 30, rw = leftW - 54;

            fillRect(rx, ry, rw, rowH, focused ? kSurfaceAlt : kSurface, 250);
            drawBorder(rx, ry, rw, rowH, focused ? 2 : 1, focused ? kCyberCyan : kBorderDim, focused ? 255 : 180);

            fillRect(rx + 12, ry + 13, 48, 48, sys.signatureColor, focused ? 65 : 35);
            drawBorder(rx + 12, ry + 13, 48, 48, 1, sys.signatureColor, focused ? 220 : 110);
            drawTextCentered(fontBody_.get(), g.isFavorite ? "*" : ">", rx + 36, ry + 24,
                             g.isFavorite ? kGoldStar : sys.signatureColor, 255);

            drawTextClipped(fontBody_.get(), g.title, rx + 74, ry + 13, rw - 170, kWhite, 255);
            drawTextClipped(fontSmall_.get(), g.genre + (g.isDemo ? "  [DEMO]" : ""),
                            rx + 74, ry + 42, rw - 170, kTextDim, 210);

            int yw = measureText(fontSmall_.get(), g.releaseYear);
            drawText(fontSmall_.get(), g.releaseYear, rx + rw - yw - 18, ry + 27,
                     focused ? kCyberCyan : kTextDim, 235);
        }
    }

    int px = leftW + 4, py = 92, pw = w_ - px, ph = h_ - 154;
    fillRect(px, py, pw, ph, {12, 12, 16}, 255);
    fillRect(px, py, 2, ph, sys.signatureColor, 110);

    if (!games.empty() && ui.focusedGame >= 0 && ui.focusedGame < static_cast<int>(games.size())) {
        const auto& g = games[ui.focusedGame];
        const auto& emu = EmulatorLauncher::resolveEmulator(sys, g);
        int ix = px + 28, iw = pw - 56, iy = py + 24;

        drawTextClipped(fontTitle_.get(), g.title, ix, iy, iw, kWhite, 255);
        drawText(fontSmall_.get(), g.genre + "  |  " + emu.displayName, ix, iy + 36, sys.signatureColor, 240);

        int artY = iy + 68, artH = 210;
        SDL_Texture* art = loadImageCached(g.boxArtPath);
        if (art) {
            fillRect(ix, artY, iw, artH, {6, 6, 8}, 255);
            drawBorder(ix, artY, iw, artH, 2, sys.signatureColor, 160);
            int tw = 0, th = 0;
            SDL_QueryTexture(art, nullptr, nullptr, &tw, &th);
            float scale = std::min(static_cast<float>(iw - 12) / std::max(1, tw),
                                   static_cast<float>(artH - 12) / std::max(1, th));
            int dw = static_cast<int>(tw * scale), dh = static_cast<int>(th * scale);
            SDL_Rect dst{ix + (iw - dw) / 2, artY + (artH - dh) / 2, dw, dh};
            SDL_RenderCopy(ren_, art, nullptr, &dst);
        } else {
            drawStylizedCartridge(ix, artY, iw, artH, g, sys.signatureColor);
        }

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

        my += 8;
        drawTextWrapped(fontSmall_.get(), g.description, ix, my, iw, 5, 22, kWhite, 185);

        int btnY = py + ph - 74;
        fillRect(ix, btnY, iw, 52, sys.signatureColor, 245);
        drawBorder(ix, btnY, iw, 52, 2, kWhite, 90);
        drawTextCentered(fontBody_.get(), "LAUNCH GAME  (" + ui.keyName(0) + ")", ix + iw / 2, btnY + 14, kWhite, 255);
    }

    fillRect(0, h_ - 62, w_, 62, {8, 8, 10}, 245);
    fillRect(0, h_ - 62, w_, 1, kBorderDim, 160);
    int fx = 30;
    drawFooterHint(fx, h_ - 44, ui.keyName(0), "LAUNCH", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, ui.keyName(1), "CONSOLES", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, ui.keyName(3), "FAVORITE", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, ui.keyName(6), "SORT", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, ui.keyName(8), "EMU CORE", sys.signatureColor);
    drawFooterHint(fx, h_ - 44, ui.keyName(9), "SCARAB MENU", sys.signatureColor);
}

void ScarabRenderer::drawQuickMenu(const UIState& ui, const GameSystem& sys, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 195);

    int mw = 910, mh = 780;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;

    fillRect(mx, my, mw, mh, {14, 12, 20}, 252);
    drawBorder(mx, my, mw, mh, 2, kNeonPurple, 255);
    fillRect(mx, my, mw, 6, kNeonPurple, 255);

    drawScarabLogo(mx + 22, my + 16, 52);
    drawText(fontTitle_.get(), "SCARAB OS   /   QUICK MENU", mx + 86, my + 18, kWhite, 255);
    drawText(fontSmall_.get(), "RETROID POCKET NOVA", mx + 86, my + 52, kNeonPurple, 230);

    std::string netSummary = hw.net.airplaneMode ? "AIRPLANE ON"
                           : (!hw.net.activeSsid.empty() ? ("WIFI: " + hw.net.activeSsid) : "OPEN NETWORK >");
    std::string rgbSummary = std::string(HardwareController::rgbModeName(hw.rgb.mode)) + " >";
    std::string romSummary = hw.webdropRunning ? "WEBDROP LIVE :8080 >" : "USB / WEBDROP / SMB >";
    std::string updSummary = hw.update.updateAvailable
        ? ("NEW: " + hw.update.latestTag + " !")
        : (hw.update.staged ? "STAGED - REBOOT >" : "CHECK GITHUB >");

    std::vector<std::pair<std::string, std::string>> items = {
        {"Import ROMs & BIOS (USB / WebDrop)", romSummary},
        {"Emulator & Core Manager", std::to_string(hw.rpNovaScale) + "x VULKAN 4:3 >"},
        {"ScarabOS Releases", updSummary},
        {"Library & Text Size", ui.options.empty() ? "OPEN" : ui.options.front().value + "  /  CUSTOMIZE >"},
        {"Network, Wi-Fi & Airplane Mode", netSummary},
        {"RGB Joystick Lights Studio", rgbSummary},
        {"Controller Validator & Rumble Test", "TEST STICKS / BUTTONS >"},
        {"Button Remapping", "SCARABOS CONTROLS >"},
        {"SM8550 Power Profile", HardwareController::powerProfileName(hw.powerProfile)},
        {"AMOLED Refresh Rate", std::to_string(hw.refreshHz) + " Hz (1280x960 4:3)"},
        {"Active Cooling Fan", HardwareController::fanProfileName(hw.fanProfile)},
        {"Display Brightness", std::to_string(hw.brightnessPercent) + " %"},
        {"Audio Volume", std::to_string(hw.volumePercent) + " %"},
        {"Appearance", hw.amoledPureBlack ? "PURE BLACK" : "NEON FLOW"},
        {"Rescan /storage/roms", "REFRESH LIBRARY"},
        {"Switch to EmulationStation", "FALLBACK UI"},
        {"Sleep (SM8550 Deep Suspend)", "SUSPEND NOW"},
        {"Reboot / Power Off", "LEFT/RIGHT THEN A"}
    };

    const int maxVis = 13;
    int total = static_cast<int>(items.size());
    int start = std::max(0, ui.quickMenuIndex - maxVis / 2);
    if (start + maxVis > total) start = std::max(0, total - maxVis);

    int iy = my + 88;
    int rowH = 44;
    for (int i = start; i < std::min(total, start + maxVis); ++i) {
        bool sel = (i == ui.quickMenuIndex);
        ColorRGB accent = (i < 6) ? kCyberCyan : kNeonPurple;
        if (i == 2 && hw.update.updateAvailable) accent = kGoldStar;
        fillRect(mx + 22, iy, mw - 44, rowH, sel ? kSurfaceAlt : ColorRGB{18, 18, 24}, 250);
        drawBorder(mx + 22, iy, mw - 44, rowH, sel ? 2 : 1, sel ? accent : kBorderDim, sel ? 255 : 140);

        if (sel) fillRect(mx + 22, iy, 5, rowH, kMagenta, 255);
        int vw = measureText(fontSmall_.get(), items[i].second);
        drawTextClipped(fontBody_.get(), items[i].first, mx + 36, iy + 10, mw - vw - 90, kWhite, 255);
        drawText(fontSmall_.get(), items[i].second, mx + mw - vw - 36, iy + 13,
                 sel ? accent : (i == 2 && hw.update.updateAvailable ? kGoldStar : kTextDim), 255);
        iy += rowH + 5;
    }

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Scroll (" + std::to_string(ui.quickMenuIndex + 1) + "/" +
                     std::to_string(total) + ")  |  A / LEFT / RIGHT: Open/Change  |  B/START: Close",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawNetworkModal(const UIState& ui, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 210);

    int mw = 860, mh = 760;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;

    fillRect(mx, my, mw, mh, {12, 14, 20}, 254);
    drawBorder(mx, my, mw, mh, 2, kCyberCyan, 255);
    fillRect(mx, my, mw, 6, kCyberCyan, 255);

    drawText(fontTitle_.get(), "NETWORK, WI-FI & AIRPLANE MODE", mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "Retroid Pocket Nova Wi-Fi 7 / BT 5.3  |  NetworkManager + rfkill", mx + 28, my + 54, kCyberCyan, 230);

    // Live Status Banner
    int sx = mx + 26, sy = my + 86, sw = mw - 52, sh = 76;
    fillRect(sx, sy, sw, sh, {18, 22, 32}, 250);
    drawBorder(sx, sy, sw, sh, 1, hw.net.airplaneMode ? kGoldStar : kCyberCyan, 170);

    std::string connStr = hw.net.airplaneMode
        ? "AIRPLANE MODE ACTIVE (ALL RADIOS OFF)"
        : (!hw.net.activeSsid.empty()
            ? ("CONNECTED: " + hw.net.activeSsid + " (" + std::to_string(hw.net.signalPercent) + "%)")
            : (hw.net.wifiEnabled ? "WI-FI ENABLED - NOT CONNECTED" : "WI-FI DISABLED"));
    drawText(fontBody_.get(), connStr, sx + 18, sy + 12,
             hw.net.airplaneMode ? kGoldStar : (!hw.net.activeSsid.empty() ? kGreenOk : kWhite), 255);
    drawText(fontSmall_.get(), "IP ADDRESS: " + hw.net.ipAddress + "   |   SSH: ssh root@" +
             (hw.net.ipAddress == "Offline" ? "<IP>" : hw.net.ipAddress),
             sx + 18, sy + 44, kTextDim, 225);

    // Fixed Control Rows (0..4) + Discovered Networks (5..)
    std::vector<std::pair<std::string, std::string>> controls = {
        {"Airplane Mode", hw.net.airplaneMode ? "ON (ALL RADIOS OFF)" : "OFF"},
        {"Wi-Fi Radio", hw.net.wifiEnabled ? "ENABLED" : "DISABLED"},
        {"Bluetooth Radio", hw.net.bluetoothEnabled ? "ENABLED" : "DISABLED"},
        {"Scan Nearby Wi-Fi Networks", "PRESS A TO SCAN"},
        {"Disconnect Current Wi-Fi", hw.net.activeSsid.empty() ? "NONE" : "DISCONNECT"}
    };

    int iy = sy + sh + 16;
    int rowH = 44;
    for (int i = 0; i < static_cast<int>(controls.size()); ++i) {
        bool sel = (ui.netMenuIndex == i);
        fillRect(mx + 26, iy, mw - 52, rowH, sel ? kSurfaceAlt : ColorRGB{18, 20, 26}, 250);
        drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? kCyberCyan : kBorderDim, sel ? 255 : 150);
        drawText(fontBody_.get(), controls[i].first, mx + 42, iy + 10, kWhite, 255);
        int vw = measureText(fontSmall_.get(), controls[i].second);
        ColorRGB vc = sel ? kCyberCyan : kTextDim;
        if (i == 0 && hw.net.airplaneMode) vc = kGoldStar;
        if (i == 1 && hw.net.wifiEnabled) vc = kGreenOk;
        drawText(fontSmall_.get(), controls[i].second, mx + mw - vw - 42, iy + 13, vc, 255);
        iy += rowH + 6;
    }

    // Available Networks Section
    iy += 8;
    drawText(fontSmall_.get(), "AVAILABLE WI-FI ACCESS POINTS (PRESS A TO CONNECT)", mx + 28, iy, kNeonPurple, 240);
    iy += 24;

    if (hw.net.networks.empty()) {
        fillRect(mx + 26, iy, mw - 52, 160, {16, 16, 22}, 235);
        drawBorder(mx + 26, iy, mw - 52, 160, 1, kBorderDim, 140);
        drawTextCentered(fontBody_.get(), "No scanned networks yet", w_ / 2, iy + 54, kTextDim, 210);
        drawTextCentered(fontSmall_.get(), "Select 'Scan Nearby Wi-Fi Networks' above and press (A)", w_ / 2, iy + 92, kTextDim, 175);
    } else {
        int maxVis = 5;
        int selNet = std::max(0, ui.netMenuIndex - 5);
        int start = std::max(0, selNet - maxVis / 2);
        for (int idx = start; idx < std::min(static_cast<int>(hw.net.networks.size()), start + maxVis); ++idx) {
            const auto& net = hw.net.networks[idx];
            bool sel = (ui.netMenuIndex == 5 + idx);
            fillRect(mx + 26, iy, mw - 52, 46, sel ? kSurfaceAlt : ColorRGB{16, 18, 24}, 250);
            drawBorder(mx + 26, iy, mw - 52, 46, sel ? 2 : 1, sel ? kNeonPurple : kBorderDim, sel ? 255 : 140);

            std::string tag = net.connected ? "[ACTIVE] " : "";
            drawTextClipped(fontBody_.get(), tag + net.ssid, mx + 42, iy + 11, mw - 280,
                            net.connected ? kGreenOk : kWhite, 255);
            std::string meta = (net.security.empty() ? "OPEN" : net.security) + "  |  " + std::to_string(net.signal) + "%";
            int vw = measureText(fontSmall_.get(), meta);
            drawText(fontSmall_.get(), meta, mx + mw - vw - 42, iy + 14, sel ? kCyberCyan : kTextDim, 240);
            iy += 52;
        }
    }

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Navigate  |  A / LEFT / RIGHT: Toggle or Connect  |  B: Back to Menu",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawWifiKeyboardModal(const UIState& ui) {
    fillRect(0, 0, w_, h_, kPitchBlack, 225);

    int mw = 920, mh = 540;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;
    fillRect(mx, my, mw, mh, {14, 12, 22}, 255);
    drawBorder(mx, my, mw, mh, 2, kNeonPurple, 255);
    fillRect(mx, my, mw, 6, kNeonPurple, 255);

    drawText(fontTitle_.get(), "WI-FI PASSWORD // " + ui.wifiTargetSsid, mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "Use D-Pad + (A) to type  |  (X) Delete  |  (Y) Shift  |  (START) Connect", mx + 28, my + 56, kCyberCyan, 230);

    // Password input field
    fillRect(mx + 28, my + 88, mw - 56, 54, {8, 8, 12}, 255);
    drawBorder(mx + 28, my + 88, mw - 56, 54, 2, kCyberCyan, 200);
    drawTextClipped(fontTitle_.get(), ui.wifiPasswordBuf + "_", mx + 44, my + 100, mw - 88, kWhite, 255);

    static const std::vector<std::vector<std::string>> kRowsLower = {
        {"1","2","3","4","5","6","7","8","9","0","-","_"},
        {"q","w","e","r","t","y","u","i","o","p","@","!"},
        {"a","s","d","f","g","h","j","k","l",".","$","#"},
        {"SHIFT","z","x","c","v","b","n","m","SPACE","DEL","CONNECT"}
    };
    static const std::vector<std::vector<std::string>> kRowsUpper = {
        {"!","@","#","$","%","^","&","*","(",")","+","="},
        {"Q","W","E","R","T","Y","U","I","O","P","?","/"},
        {"A","S","D","F","G","H","J","K","L",":",";","~"},
        {"SHIFT","Z","X","C","V","B","N","M","SPACE","DEL","CONNECT"}
    };
    const auto& rows = ui.kbShift ? kRowsUpper : kRowsLower;

    int ky = my + 166;
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        int cols = static_cast<int>(rows[r].size());
        int totalW = mw - 56;
        int gap = 8;
        int kw = (totalW - (cols - 1) * gap) / cols;
        int kh = 68;
        int kx = mx + 28;
        for (int c = 0; c < cols; ++c) {
            bool sel = (r == ui.kbRow && c == ui.kbCol);
            bool isConnect = (rows[r][c] == "CONNECT");
            ColorRGB bg = sel ? kNeonPurple : (isConnect ? ColorRGB{22, 62, 46} : ColorRGB{22, 22, 30});
            ColorRGB bd = sel ? kWhite : (isConnect ? kGreenOk : kBorderDim);
            fillRect(kx, ky, kw, kh, bg, 255);
            drawBorder(kx, ky, kw, kh, sel ? 2 : 1, bd, 255);
            drawTextCentered(rows[r][c].size() > 2 ? fontSmall_.get() : fontBody_.get(),
                             rows[r][c], kx + kw / 2, ky + 22, kWhite, 255);
            kx += kw + gap;
        }
        ky += kh + 10;
    }

    drawTextCentered(fontSmall_.get(), "B: Cancel  |  START or CONNECT: Join Network",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawRgbLightsModal(const UIState& ui, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 210);

    int mw = 880, mh = 760;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;
    fillRect(mx, my, mw, mh, {14, 12, 20}, 254);
    drawBorder(mx, my, mw, mh, 2, kNeonPurple, 255);
    fillRect(mx, my, mw, 6, kNeonPurple, 255);

    drawText(fontTitle_.get(), "RGB JOYSTICK LIGHTS STUDIO // RP NOVA", mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), hw.rgb.mode == RgbMode::NeonFlow ? "Neon Flow   /   12-second cycle   /   Editing colors returns to Static" : "Left and right stick lighting   /   Changes save automatically",
             mx + 28, my + 54, kNeonPurple, 230);

    // Live Dual Stick Ring Preview Box
    int pvX = mx + 26, pvY = my + 86, pvW = mw - 52, pvH = 178;
    fillRect(pvX, pvY, pvW, pvH, {6, 6, 10}, 255);
    drawBorder(pvX, pvY, pvW, pvH, 1, kBorderDim, 180);

    ColorRGB rightCol{static_cast<uint8_t>(hw.rgb.r), static_cast<uint8_t>(hw.rgb.g), static_cast<uint8_t>(hw.rgb.b)};
    ColorRGB leftCol = hw.rgb.dualTone
        ? ColorRGB{static_cast<uint8_t>(hw.rgb.lr), static_cast<uint8_t>(hw.rgb.lg), static_cast<uint8_t>(hw.rgb.lb)}
        : rightCol;

    const bool flow = hw.rgb.mode == RgbMode::NeonFlow;
    if (flow) {
        const auto tick = bootMillis() / 100;
        leftCol = flowColor(tick, true);
        rightCol = flowColor(tick, false);
    }
    uint8_t glowA = static_cast<uint8_t>(std::clamp(hw.rgb.brightness, 0, 255));
    auto drawStickPreview = [&](int cx, int cy, ColorRGB col, const std::string& label) {
        if (hw.rgb.mode != RgbMode::Off) {
            drawCircle(cx, cy, 66, col, static_cast<uint8_t>(glowA / 4), true);
            drawCircle(cx, cy, 56, col, glowA, false);
            drawCircle(cx, cy, 54, col, glowA, false);
            drawCircle(cx, cy, 52, col, glowA, false);
        } else {
            drawCircle(cx, cy, 54, kBorderDim, 140, false);
        }
        drawCircle(cx, cy, 42, {20, 20, 26}, 255, true);
        drawCircle(cx, cy, 34, {28, 28, 36}, 255, true);
        drawTextCentered(fontSmall_.get(), label, cx, cy + 68, kTextDim, 220);
    };

    drawStickPreview(pvX + pvW / 3, pvY + 78, leftCol, "LEFT HALL STICK");
    drawStickPreview(pvX + (pvW * 2) / 3, pvY + 78, rightCol, "RIGHT HALL STICK");

    int brPct = (hw.rgb.brightness * 100) / 255;
    std::vector<std::pair<std::string, std::string>> items = {
        {"Lighting Mode / Effect", HardwareController::rgbModeName(hw.rgb.mode)},
        {"Color Preset", flow ? "VIOLET / CYAN" : hw.rgb.presetIndex < 0 ? "CUSTOM" : HardwareController::rgbPresetName(hw.rgb.presetIndex)},
        {"LED Brightness", std::to_string(brPct) + " % (" + std::to_string(hw.rgb.brightness) + "/255)"},
        {"Red Channel (R)", std::to_string(hw.rgb.r) + " / 255"},
        {"Green Channel (G)", std::to_string(hw.rgb.g) + " / 255"},
        {"Blue Channel (B)", std::to_string(hw.rgb.b) + " / 255"},
        {"Left / Right Stick Sync", flow ? "OPPOSITE PHASE" : hw.rgb.dualTone ? "DUAL-TONE" : "SYNCED (BOTH STICKS)"},
        {"Turn Off All Stick Lights", "KEEP SAVED BRIGHTNESS"},
        {"Apply & Save RGB Settings", "WRITE TO RP NOVA HARDWARE"}
    };

    int iy = pvY + pvH + 18;
    int rowH = 44;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        bool sel = (ui.rgbMenuIndex == i);
        fillRect(mx + 26, iy, mw - 52, rowH, sel ? kSurfaceAlt : ColorRGB{18, 18, 24}, 250);
        drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? kNeonPurple : kBorderDim, sel ? 255 : 150);

        drawText(fontBody_.get(), items[i].first, mx + 42, iy + 10, kWhite, 255);

        // Draw mini color bar for R/G/B/Brightness rows
        if (i >= 2 && i <= 5) {
            int val = (i == 2) ? hw.rgb.brightness : (i == 3 ? hw.rgb.r : (i == 4 ? hw.rgb.g : hw.rgb.b));
            ColorRGB barC = (i == 2) ? kNeonPurple : (i == 3 ? kAlertRed : (i == 4 ? kGreenOk : ColorRGB{56, 150, 255}));
            int bx = mx + mw - 350, bw = 140;
            fillRect(bx, iy + 16, bw, 12, {10, 10, 14}, 255);
            fillRect(bx, iy + 16, (bw * val) / 255, 12, barC, 255);
            drawBorder(bx, iy + 16, bw, 12, 1, kBorderDim, 200);
        }

        int vw = measureText(fontSmall_.get(), items[i].second);
        drawText(fontSmall_.get(), items[i].second, mx + mw - vw - 42, iy + 13, sel ? kNeonPurple : kTextDim, 255);
        iy += rowH + 6;
    }

    drawTextCentered(fontSmall_.get(), "Left / Right: Adjust    " + ui.keyName(2) + ": Red / blue test    " + ui.keyName(0) + ": Apply    " + ui.keyName(1) + ": Back",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawControllerTestModal(const UIState& ui, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 245);

    int mx = 36, my = 28, mw = w_ - 72, mh = h_ - 56;
    fillRect(mx, my, mw, mh, {10, 10, 16}, 255);
    drawBorder(mx, my, mw, mh, 2, kCyberCyan, 255);
    fillRect(mx, my, mw, 6, kCyberCyan, 255);

    const auto& c = ui.ctrlLive;
    drawText(fontTitle_.get(), "RETROID POCKET NOVA // CONTROLLER VALIDATOR", mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "DEVICE: " + c.controllerName + "  |  BUTTONS VERIFIED: " +
             std::to_string(c.totalButtonsTested) + "/18", mx + 28, my + 54, kCyberCyan, 235);

    // L2 / R2 Analog Trigger Bars
    auto drawTriggerBar = [&](int x, int y, int bw, const std::string& label, float val, bool shoulderPressed, const std::string& shLabel) {
        fillRect(x, y, bw, 48, {18, 18, 26}, 255);
        drawBorder(x, y, bw, 48, 2, val > 0.05f ? kCyberCyan : kBorderDim, 220);
        int fillW = static_cast<int>((bw - 6) * std::clamp(val, 0.0f, 1.0f));
        if (fillW > 0) fillRect(x + 3, y + 3, fillW, 42, kCyberCyan, 175);
        std::string txt = label + " ANALOG: " + std::to_string(static_cast<int>(val * 100.0f)) + "%";
        drawText(fontBody_.get(), txt, x + 16, y + 12, kWhite, 255);

        // L1 / R1 Shoulder pill below
        fillRect(x, y + 58, bw, 42, shoulderPressed ? kNeonPurple : ColorRGB{20, 20, 28}, 255);
        drawBorder(x, y + 58, bw, 42, 2, shoulderPressed ? kWhite : kBorderDim, 220);
        drawTextCentered(fontBody_.get(), shLabel + (shoulderPressed ? " [PRESSED]" : ""), x + bw / 2, y + 68, kWhite, 255);
    };

    drawTriggerBar(mx + 36, my + 96, 360, "L2", c.trigL2, c.btnL1, "L1 BUMPER");
    drawTriggerBar(mx + mw - 396, my + 96, 360, "R2", c.trigR2, c.btnR1, "R1 BUMPER");

    // Top Center: M1 / M2 & System Buttons
    auto drawBtnBox = [&](int x, int y, int bw, int bh, const std::string& lbl, bool active, ColorRGB activeCol = kNeonPurple) {
        fillRect(x, y, bw, bh, active ? activeCol : ColorRGB{20, 20, 28}, 255);
        drawBorder(x, y, bw, bh, 2, active ? kWhite : kBorderDim, 230);
        drawTextCentered(fontSmall_.get(), lbl, x + bw / 2, y + (bh - 16) / 2, kWhite, 255);
    };

    int midX = mx + mw / 2;
    drawBtnBox(midX - 180, my + 96, 170, 44, "M1 (F2)", c.btnM1, kGoldStar);
    drawBtnBox(midX + 10,  my + 96, 170, 44, "M2 (F3)", c.btnM2, kGoldStar);
    drawBtnBox(midX - 194, my + 150, 92, 42, "BACK", c.btnBack,
               (c.testedMask & (1u << 17)) ? kGreenOk : kCyberCyan);
    drawBtnBox(midX - 96, my + 150, 92, 42, "SELECT", c.btnSelect, kGreenOk);
    drawBtnBox(midX + 2,   my + 150, 92, 42, "HOME",   c.btnHome,   kGreenOk);
    drawBtnBox(midX + 100, my + 150, 92, 42, "START",  c.btnStart,  kGreenOk);

    // Middle Left: D-PAD Cross
    int dcx = mx + 170, dcy = my + 340;
    drawTextCentered(fontSmall_.get(), "D-PAD", dcx, dcy - 108, kTextDim, 220);
    drawBtnBox(dcx - 32, dcy - 84, 64, 54, "UP",    c.dpadUp,    kCyberCyan);
    drawBtnBox(dcx - 32, dcy + 30, 64, 54, "DOWN",  c.dpadDown,  kCyberCyan);
    drawBtnBox(dcx - 94, dcy - 27, 64, 54, "LEFT",  c.dpadLeft,  kCyberCyan);
    drawBtnBox(dcx + 30, dcy - 27, 64, 54, "RIGHT", c.dpadRight, kCyberCyan);
    fillRect(dcx - 28, dcy - 23, 56, 46, {16, 16, 22}, 255);

    // Middle Right: ABXY Diamond
    int fcx = mx + mw - 170, fcy = my + 340;
    drawTextCentered(fontSmall_.get(), "FACE BUTTONS", fcx, fcy - 108, kTextDim, 220);
    drawBtnBox(fcx - 32, fcy - 84, 64, 54, "X", c.btnX, {66, 135, 245});
    drawBtnBox(fcx - 32, fcy + 30, 64, 54, "B", c.btnB, kAlertRed);
    drawBtnBox(fcx - 94, fcy - 27, 64, 54, "Y", c.btnY, kGoldStar);
    drawBtnBox(fcx + 30, fcy - 27, 64, 54, "A", c.btnA, kGreenOk);

    // Center-Bottom: Dual Hall-Effect Analog Stick Circular Radar Scopes
    auto drawStickRadar = [&](int cx, int cy, int r, float sx, float sy, bool click, const std::vector<StickPoint>& trail, const std::string& label) {
        drawCircle(cx, cy, r, {16, 16, 24}, 255, true);
        drawCircle(cx, cy, r, click ? kGoldStar : kNeonPurple, 240, false);
        drawCircle(cx, cy, r / 2, kBorderDim, 140, false);
        drawCircle(cx, cy, static_cast<int>(r * 0.12f), kBorderDim, 180, false); // deadzone ring
        drawLineThick(cx - r, cy, cx + r, cy, 1, kBorderDim, 120);
        drawLineThick(cx, cy - r, cx, cy + r, 1, kBorderDim, 120);

        // Circularity trail dots
        for (const auto& pt : trail) {
            int tx = cx + static_cast<int>(pt.x * (r - 6));
            int ty = cy + static_cast<int>(pt.y * (r - 6));
            fillRect(tx - 2, ty - 2, 4, 4, kNeonPurple, 140);
        }

        // Live stick dot
        int px = cx + static_cast<int>(std::clamp(sx, -1.0f, 1.0f) * (r - 6));
        int py = cy + static_cast<int>(std::clamp(sy, -1.0f, 1.0f) * (r - 6));
        drawCircle(px, py, 10, kCyberCyan, 255, true);
        drawCircle(px, py, 14, kCyberCyan, 110, false);

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << "X:" << sx << "  Y:" << sy;
        drawTextCentered(fontBody_.get(), label + (click ? " [CLICK]" : ""), cx, cy + r + 14, click ? kGoldStar : kWhite, 255);
        drawTextCentered(fontSmall_.get(), oss.str(), cx, cy + r + 42, kTextDim, 220);
    };

    drawStickRadar(midX - 185, my + 485, 115, c.leftX, c.leftY, c.btnL3, c.leftTrail, "LEFT STICK (L3)");
    drawStickRadar(midX + 185, my + 485, 115, c.rightX, c.rightY, c.btnR3, c.rightTrail, "RIGHT STICK (R3)");

    // Bottom Haptic Rumble Banner + Safe Exit Hint
    int rbY = my + mh - 126;
    bool rumb = c.rumbleActive && SDL_GetTicks() < c.rumbleExpireTick;
    fillRect(mx + 220, rbY, mw - 440, 48, rumb ? ColorRGB{58, 22, 92} : ColorRGB{20, 20, 28}, 255);
    drawBorder(mx + 220, rbY, mw - 440, 48, 2, rumb ? kNeonPurple : kBorderDim, 230);
    drawTextCentered(fontBody_.get(),
                     rumb ? "HAPTIC DUAL-MOTOR RUMBLE ACTIVE!" : "PRESS L1 + R1 (or T) TO TEST HAPTIC RUMBLE",
                     w_ / 2, rbY + 12, rumb ? kWhite : kTextDim, 255);

    drawTextCentered(fontSmall_.get(),
                     "Test buttons and sticks  |  Exit: START + SELECT or ESC twice",
                     w_ / 2, my + mh - 42, kCyberCyan, 235);
}

void ScarabRenderer::drawRomImporterModal(const UIState& ui, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 210);
    int mw = 880, mh = 740;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;

    fillRect(mx, my, mw, mh, {12, 14, 20}, 254);
    drawBorder(mx, my, mw, mh, 2, kCyberCyan, 255);
    fillRect(mx, my, mw, 6, kCyberCyan, 255);

    drawText(fontTitle_.get(), "ROM & BIOS IMPORTER // WIRELESS + USB", mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "Drop ROMs from phone/PC browser over Wi-Fi or auto-import from any USB drive",
             mx + 28, my + 54, kCyberCyan, 230);

    // Live Transfer Status Card
    int cx = mx + 26, cy = my + 88, cw = mw - 52, ch = 122;
    fillRect(cx, cy, cw, ch, {18, 22, 32}, 250);
    drawBorder(cx, cy, cw, ch, 1, hw.webdropRunning ? kGreenOk : kCyberCyan, 180);

    std::string ip = (hw.net.ipAddress.empty() || hw.net.ipAddress == "Offline") ? "<CONNECT WI-FI FIRST>" : hw.net.ipAddress;
    drawText(fontBody_.get(), hw.lastImportSummary, cx + 18, cy + 14,
             hw.webdropRunning ? kGreenOk : kWhite, 255);
    drawText(fontSmall_.get(), "WEBDROP URL:  http://" + ip + ":8080   (Open in phone or PC browser)",
             cx + 18, cy + 48, kCyberCyan, 240);
    drawText(fontSmall_.get(), "SMB SHARE:    \\\\" + ip + "\\roms   |   SFTP: sftp://root@" + ip + "/storage/roms (pass: scarab)",
             cx + 18, cy + 76, kTextDim, 225);

    std::vector<std::pair<std::string, std::string>> items = {
        {"Wireless WebDrop Browser Upload (:8080)", hw.webdropRunning ? "RUNNING (PRESS A TO STOP)" : "OFF (PRESS A TO START)"},
        {"Auto-Import ROMs & BIOS from USB Drive", "SCAN /media & AUTO-SORT"},
        {"Create / Repair All 24 ROM & BIOS Folders", "/storage/roms/<system>"},
        {"Rescan Full ROM Library Now", std::to_string(ui.totalScannedRoms) + " PHYSICAL ROMS LINKED"},
        {"Open Network / Wi-Fi Setup", hw.net.activeSsid.empty() ? "NOT CONNECTED" : hw.net.activeSsid}
    };

    int iy = cy + ch + 22;
    int rowH = 54;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        bool sel = (ui.romImpIndex == i);
        fillRect(mx + 26, iy, mw - 52, rowH, sel ? kSurfaceAlt : ColorRGB{18, 20, 26}, 250);
        drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? kCyberCyan : kBorderDim, sel ? 255 : 150);
        drawText(fontBody_.get(), items[i].first, mx + 42, iy + 15, kWhite, 255);
        int vw = measureText(fontSmall_.get(), items[i].second);
        ColorRGB vc = sel ? kCyberCyan : kTextDim;
        if (i == 0 && hw.webdropRunning) vc = kGreenOk;
        drawText(fontSmall_.get(), items[i].second, mx + mw - vw - 42, iy + 18, vc, 255);
        iy += rowH + 10;
    }

    // Supported auto-sort tip box
    int tx = mx + 26, ty = iy + 14, tw = mw - 52, th = 128;
    fillRect(tx, ty, tw, th, {14, 12, 22}, 240);
    drawBorder(tx, ty, tw, th, 1, kNeonPurple, 140);
    drawText(fontSmall_.get(), "SMART USB AUTO-SORTER & SWITCH SETUP", tx + 18, ty + 14, kNeonPurple, 240);
    drawText(fontSmall_.get(), "- Copies system folders (USB/roms/ps2, switch, gamecube, 3ds, bios...) without overwriting.", tx + 18, ty + 42, kTextDim, 220);
    drawText(fontSmall_.get(), "- Auto-sorts loose files in USB root by extension (.nsp/.xci, .rvz, .cci, .sfc, .gba, .z64, .nds).", tx + 18, ty + 68, kTextDim, 220);
    drawText(fontSmall_.get(), "- For Switch (Eden): upload prod.keys & title.keys into /storage/roms/bios/switch/ via WebDrop.", tx + 18, ty + 94, kTextDim, 220);

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Select  |  A: Execute / Toggle  |  B: Back to Menu",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawEmulatorManagerModal(const UIState& ui,
                                              const std::vector<GameSystem>& systems,
                                              const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 210);
    int mw = 940, mh = 780;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;

    fillRect(mx, my, mw, mh, {14, 12, 20}, 254);
    drawBorder(mx, my, mw, mh, 2, kNeonPurple, 255);
    fillRect(mx, my, mw, 6, kNeonPurple, 255);

    drawText(fontTitle_.get(), "EMULATOR & CORE MANAGER // 24 SYSTEMS", mx + 28, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "Switch active emulator/core per console & tune RP Nova 4:3 Vulkan resolution",
             mx + 28, my + 54, kNeonPurple, 230);

    // Top 2 global preset controls (index 0 & 1), followed by all 24 systems (index 2..25)
    HardwareController probe;
    int totalRows = 2 + static_cast<int>(systems.size());
    const int maxVis = 11;
    int start = std::max(0, ui.emuMgrIndex - maxVis / 2);
    if (start + maxVis > totalRows) start = std::max(0, totalRows - maxVis);

    int iy = my + 90;
    int rowH = 50;
    for (int idx = start; idx < std::min(totalRows, start + maxVis); ++idx) {
        bool sel = (idx == ui.emuMgrIndex);
        fillRect(mx + 26, iy, mw - 52, rowH, sel ? kSurfaceAlt : ColorRGB{18, 18, 24}, 250);

        if (idx == 0) {
            drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? kCyberCyan : kBorderDim, sel ? 255 : 150);
            drawText(fontBody_.get(), "RP Nova 4:3 Internal Resolution Scale", mx + 42, iy + 13, kWhite, 255);
            std::string val = std::to_string(hw.rpNovaScale) + "x (" +
                              (hw.rpNovaScale == 3 ? "960p NATIVE 4:3" : (hw.rpNovaScale == 4 ? "1280p ULTRA" : "PERFORMANCE")) + ")";
            int vw = measureText(fontSmall_.get(), val);
            drawText(fontSmall_.get(), val, mx + mw - vw - 42, iy + 16, sel ? kCyberCyan : kGreenOk, 255);
        } else if (idx == 1) {
            drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? kCyberCyan : kBorderDim, sel ? 255 : 150);
            drawText(fontBody_.get(), "Apply Adreno 740 Vulkan + 4:3 Presets to Emulators", mx + 42, iy + 13, kWhite, 255);
            std::string val = "PRESS A TO APPLY";
            int vw = measureText(fontSmall_.get(), val);
            drawText(fontSmall_.get(), val, mx + mw - vw - 42, iy + 16, sel ? kCyberCyan : kTextDim, 255);
        } else {
            const auto& sys = systems[idx - 2];
            const auto& emu = sys.emulators[std::clamp(sys.selectedEmulatorIdx, 0, static_cast<int>(sys.emulators.size()) - 1)];
            bool ok = probe.isEmulatorInstalled(emu.id);

            drawBorder(mx + 26, iy, mw - 52, rowH, sel ? 2 : 1, sel ? sys.signatureColor : kBorderDim, sel ? 255 : 150);
            fillRect(mx + 26, iy, 6, rowH, sys.signatureColor, 240);

            drawText(fontBody_.get(), sys.shortLogo, mx + 44, iy + 13, kWhite, 255);
            std::string statusTag = ok ? "[INSTALLED]" : "[APPIMAGE REQ]";
            drawText(fontSmall_.get(), statusTag, mx + 290, iy + 16, ok ? kGreenOk : kGoldStar, 235);

            std::string emuTxt = "< " + emu.displayName + " >";
            int vw = measureText(fontSmall_.get(), emuTxt);
            drawText(fontSmall_.get(), emuTxt, mx + mw - vw - 42, iy + 16,
                     sel ? sys.signatureColor : kTextDim, 255);
        }
        iy += rowH + 6;
    }

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Browse Systems (" + std::to_string(ui.emuMgrIndex + 1) + "/" +
                     std::to_string(totalRows) + ")  |  LEFT/RIGHT or A: Switch Core/Scale  |  B: Back",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawUpdaterModal(const UIState& ui, const HardwareStatus& hw) {
    fillRect(0, 0, w_, h_, kPitchBlack, 210);
    int mw = 840, mh = 660;
    int mx = (w_ - mw) / 2, my = (h_ - mh) / 2;

    ColorRGB borderCol = hw.update.updateAvailable ? kGoldStar : kCyberCyan;
    fillRect(mx, my, mw, mh, {12, 14, 20}, 254);
    drawBorder(mx, my, mw, mh, 2, borderCol, 255);
    fillRect(mx, my, mw, 6, borderCol, 255);

    drawScarabLogo(mx + 26, my + 18, 56);
    drawText(fontTitle_.get(), "SCARAB OS // RELEASE CHECK", mx + 96, my + 20, kWhite, 255);
    drawText(fontSmall_.get(), "GitHub Releases Channel: arnaldovallellanes-cyber/ScarabOS-RP-Nova",
             mx + 96, my + 54, borderCol, 230);

    // Version comparison card
    int cx = mx + 28, cy = my + 96, cw = mw - 56, ch = 200;
    fillRect(cx, cy, cw, ch, {18, 20, 30}, 250);
    drawBorder(cx, cy, cw, ch, 1, borderCol, 175);

    std::string headline = hw.update.staged
        ? "UPDATE STAGED IN /storage/.update/ - READY TO REBOOT!"
        : (hw.update.updateAvailable
            ? ("NEW UPDATE DETECTED: " + hw.update.latestTag)
            : (hw.update.status == "OK" ? "SCARAB OS IS UP TO DATE" : "CHECK ONLINE FOR LATEST RP NOVA BUILD"));
    drawText(fontTitle_.get(), headline, cx + 22, cy + 18,
             hw.update.staged ? kGreenOk : (hw.update.updateAvailable ? kGoldStar : kWhite), 255);

    auto drawRow = [&](int y, const std::string& k, const std::string& v, ColorRGB vc = kWhite) {
        drawText(fontSmall_.get(), k, cx + 22, y, kTextDim, 200);
        drawTextClipped(fontSmall_.get(), v, cx + 240, y, cw - 260, vc, 245);
    };
    drawRow(cy + 66,  "INSTALLED VERSION", hw.osVersion + " (" + hw.update.currentVersion + ")");
    drawRow(cy + 94,  "LATEST RELEASE",    hw.update.latestTag.empty() ? "Not checked yet" : (hw.update.latestTag),
            hw.update.updateAvailable ? kGoldStar : kGreenOk);
    drawRow(cy + 122, "PACKAGE ASSET",     hw.update.assetName.empty() ? "None"
                                           : (hw.update.assetName + " (" + std::to_string(hw.update.assetMb) + " MB)"), kCyberCyan);
    drawRow(cy + 150, "INSTALLATION", "Full disk image - manual flash only", kTextDim);

    std::vector<std::pair<std::string, std::string>> items = {
        {"Check GitHub Releases for Updates Now", hw.update.status},
        {"Open Network / Wi-Fi Settings", hw.net.activeSsid.empty() ? "OFFLINE" : ("WIFI: " + hw.net.activeSsid)}
    };

    int iy = cy + ch + 26;
    int rowH = 54;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        bool sel = (ui.updaterIndex == i);
        fillRect(mx + 28, iy, mw - 56, rowH, sel ? kSurfaceAlt : ColorRGB{18, 20, 26}, 250);
        drawBorder(mx + 28, iy, mw - 56, rowH, sel ? 2 : 1, sel ? borderCol : kBorderDim, sel ? 255 : 150);
        drawText(fontBody_.get(), items[i].first, mx + 44, iy + 15, kWhite, 255);
        int vw = measureText(fontSmall_.get(), items[i].second);
        drawText(fontSmall_.get(), items[i].second, mx + mw - vw - 44, iy + 18,
                 sel ? borderCol : kTextDim, 255);
        iy += rowH + 12;
    }

    drawTextCentered(fontSmall_.get(), "UP/DOWN: Select  |  A: Execute  |  B: Back to Menu",
                     w_ / 2, my + mh - 32, kTextDim, 220);
}

void ScarabRenderer::drawToast(const UIState& ui) {
    if (ui.toastText.empty() || SDL_GetTicks() > ui.toastExpireTick) return;
    int tw = measureText(fontSmall_.get(), ui.toastText);
    int pw = std::min(w_ - 80, tw + 44);
    int px = (w_ - pw) / 2;
    int py = h_ - 118;
    fillRect(px, py, pw, 40, {22, 14, 38}, 248);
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

    if (!systems.empty()) {
        switch (ui.quickView) {
            case QuickView::Remap: {
                static const char* actions[] = {
                    "Confirm / Launch", "Back", "Scan / RGB test", "Favorite",
                    "Previous page", "Next page", "Sort", "Theme", "Change emulator",
                    "Quick menu", "Restore defaults"
                };
                fillRect(0, 0, w_, h_, kPitchBlack, 215);
                int x = (w_ - 860) / 2, y = (h_ - 806) / 2;
                fillRect(x,y,860,806,kSurface);
                drawBorder(x,y,860,806,2,kCyberCyan);
                drawScarabLogo(x+25,y+21,60);
                drawText(fontTitle_.get(), "BUTTON REMAPPING", x+104, y+22,kWhite);
                drawText(fontSmall_.get(), "ScarabOS menus only   /   Games keep their own controls",x+104,y+62,kCyberCyan);
                for (int i=0; i<11; ++i) {
                    int top = y+108+i*54;
                    bool selected = ui.bindIndex == i;
                    auto color = i==10 ? kGoldStar : kCyberCyan;
                    fillRect(x+28,top,804,48, selected ? kSurfaceAlt : kPitchBlack);
                    if (selected) drawBorder(x+28,top,804,48,2,ui.listening ? kMagenta : color);
                    drawText(fontBody_.get(),actions[i],x+50,top+11,selected ? kWhite : kTextDim);
                    auto value = i == 10 ? std::string("RESET") :
                                 selected && ui.listening ? std::string("PRESS A BUTTON") : ui.keyName(i);
                    drawText(fontBody_.get(),value,x+808-measureText(fontBody_.get(),value),top+11,color);
                }
                drawText(fontSmall_.get(), ui.listening ? "Press a new button to swap. Home or Esc cancels." :
                         "On this screen: physical A selects, B returns. Changes save automatically.",
                         x+36,y+717,kWhite);
                drawText(fontSmall_.get(), "D-pad, Home and dedicated Back stay fixed.",x+36,y+755,kCyberCyan);
                break;
            }
            case QuickView::Folders: {
                fillRect(0,0,w_,h_,kPitchBlack,215);
                int x=(w_-920)/2, y=(h_-814)/2;
                fillRect(x,y,920,814,{12,14,20},255);
                drawBorder(x,y,920,814,2,kCyberCyan,255);
                drawScarabLogo(x+26,y+20,60);
                drawText(fontTitle_.get(),"ROM FOLDER  /  "+ui.folderSystem,x+108,y+22,kWhite);
                drawTextClipped(fontSmall_.get(),ui.trail.empty() ? "Mounted storage only" : ui.trail.back(),
                                x+108,y+66,780,kCyberCyan);
                int count=int(ui.folders.size())+1;
                int start=std::clamp(ui.folderIndex-5,0,std::max(0,count-10));
                for (int i=start; i<std::min(count,start+10); ++i) {
                    int top=y+110+(i-start)*56;
                    bool active=i==ui.folderIndex;
                    std::string label=ui.trail.empty() ? (ui.chosenFolder.empty() ? "Return to library" :
                        "Remove saved folder from scan") : ui.trail.size()==1 ? "Open a subfolder below" : "Use this folder";
                    if (i) {
                        label=ui.folders[i-1];
                        if (!ui.trail.empty()) label=label.substr(label.rfind('/')+1);
                    }
                    fillRect(x+26,top,868,50,active?kSurfaceAlt:kSurface,255);
                    if (active) drawBorder(x+26,top,868,50,2,kCyberCyan);
                    drawTextClipped(fontBody_.get(),label,x+46,top+12,820,i?kWhite:kCyberCyan);
                }
                drawTextClipped(fontSmall_.get(),ui.chosenFolder.empty() ? "Only readable folders appear. Android storage may be unavailable." :
                    "Saved: "+ui.chosenFolder,x+36,y+686,850,kTextDim);
                drawTextClipped(fontSmall_.get(),ui.keyName(0)+"  Select     "+ui.keyName(1)+"  Back     "+
                    ui.keyName(4)+" / "+ui.keyName(5)+"  Page",x+36,y+748,850,kCyberCyan);
                break;
            }
            case QuickView::LibraryOptions: {
                fillRect(0, 0, w_, h_, kPitchBlack, 215);
                const int x = (w_ - 920) / 2, y = (h_ - 814) / 2;
                fillRect(x, y, 920, 814, {12, 14, 20}, 255);
                drawBorder(x, y, 920, 814, 2, kCyberCyan, 255);
                drawScarabLogo(x + 26, y + 20, 60);
                drawText(fontTitle_.get(), "LIBRARY  /  TEXT SIZE", x + 108, y + 22, kWhite);
                drawText(fontSmall_.get(), ui.keyName(0)+"  Change    "+ui.keyName(2)+"  ROM folder on system row    "+ui.keyName(1)+"  Apply", x + 108, y + 62, kCyberCyan);
                int count = static_cast<int>(ui.options.size());
                int start = std::clamp(ui.optionIndex - 5, 0, std::max(0, count - 11));
                for (int i = start; i < std::min(start + 11, count); ++i) {
                    const auto& row = ui.options[i];
                    const bool active = i == ui.optionIndex;
                    const int top = y + 104 + (i - start) * 56;
                    auto accent = row.engine ? kNeonPurple : kCyberCyan;
                    fillRect(x + 26, top, 868, 50, active ? kSurfaceAlt : kSurface, 255);
                    if (active) drawBorder(x + 26, top, 868, 50, 2, accent);
                    if (!row.engine) fillRect(x + 26, top, 4, 50, accent, 235);
                    int inset = row.engine ? 82 : 48;
                    drawTextClipped(fontBody_.get(), row.label, x + inset, top + 12, 650 - inset,
                                    active || !row.engine ? kWhite : kTextDim);
                    drawText(fontSmall_.get(), row.value, x + 866 - measureText(fontSmall_.get(), row.value),
                             top + 15, row.value == "HIDDEN" || row.value == "SYSTEM OFF" ? kTextDim : accent);
                }
                std::string hint = ui.optionIndex == 0 ? "Left / Right   100%   110%   120%" :
                    ui.optionIndex <= 2 && !ui.storageStatus.empty() ? ui.storageStatus :
                    ui.keyName(4)+" / "+ui.keyName(5)+"  Page     "+ui.keyName(2)+"  Choose extra folder for a console";
                drawTextClipped(fontSmall_.get(), hint, x + 36, y + 748, 729, kTextDim);
                drawText(fontSmall_.get(), std::to_string(ui.optionIndex + 1) + " / " + std::to_string(count),
                         x + 793, y + 748, kCyberCyan);
                break;
            }
            case QuickView::Main:
                drawQuickMenu(ui, systems[ui.highlightedSystem], hw);
                break;
            case QuickView::Network:
                drawNetworkModal(ui, hw);
                break;
            case QuickView::WifiKeyboard:
                drawWifiKeyboardModal(ui);
                break;
            case QuickView::RgbLights:
                drawRgbLightsModal(ui, hw);
                break;
            case QuickView::ControllerTest:
                drawControllerTestModal(ui, hw);
                break;
            case QuickView::RomImporter:
                drawRomImporterModal(ui, hw);
                break;
            case QuickView::EmulatorManager:
                drawEmulatorManagerModal(ui, systems, hw);
                break;
            case QuickView::Updater:
                drawUpdaterModal(ui, hw);
                break;
            case QuickView::None:
                break;
        }
    }

    drawToast(ui);
    if (ui.introActive) drawIntro(SDL_GetTicks() - ui.introStart);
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
