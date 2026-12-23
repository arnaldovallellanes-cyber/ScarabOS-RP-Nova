// Early Nova logo. No SDL, dynamic loader, storage writes or mode switches.
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <cstring>
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 1280
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

int main(int argc, char** argv) {
    bool test = argc == 3 && !strcmp(argv[1], "--test");
    if (!test && argc != 1) return 1;
    int w, h, n;
    auto pixels = stbi_load(test ? argv[2] : "/sysroot/usr/share/scarab/scarab-splash.png", &w, &h, &n, 3);
    if (!pixels || w != 1280 || h != 960) return 2;
    fb_var_screeninfo v{};
    fb_fix_screeninfo f{};
    int fd = -1;
    if (test) {
        v.xres = 1280; v.yres = 960; v.bits_per_pixel = 32;
        v.red = {16,8,0}; v.green = {8,8,0}; v.blue = {0,8,0};
        f.visual = FB_VISUAL_TRUECOLOR;
        f.line_length = 5120; f.smem_len = 960 * 5120;
    } else {
        fd = open("/dev/fb0", O_WRONLY | O_CLOEXEC);
        if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) return 3;
    }
    if (v.xres != 1280 || v.yres != 960 || v.bits_per_pixel != 32 ||
        f.type != FB_TYPE_PACKED_PIXELS || f.visual != FB_VISUAL_TRUECOLOR ||
        (uint64_t(v.xoffset)+1280)*4 > f.line_length ||
        (uint64_t(v.yoffset)+960)*f.line_length > f.smem_len) return 4;
    for (auto channel : {v.red, v.green, v.blue})
        if (channel.length != 8 || channel.offset > 24 || channel.msb_right) return 5;
    uint32_t row[1280];
    for (unsigned y=0; y<960; ++y) {
        for (unsigned x=0; x<1280; ++x) {
            auto p = pixels + (y*1280+x)*3;
            row[x] = (uint32_t(p[0]) << v.red.offset) | (uint32_t(p[1]) << v.green.offset)
                   | (uint32_t(p[2]) << v.blue.offset);
        }
        if (test) {
            if (write(STDOUT_FILENO, row, sizeof row) != sizeof row) return 6;
        } else if (pwrite(fd, row, sizeof row, (v.yoffset+y)*f.line_length+4*v.xoffset) != sizeof row) return 7;
    }
    stbi_image_free(pixels);
    if (!test) close(fd);
    return 0;
}
