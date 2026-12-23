# ScarabOS Nova splash v1
# Sourced by SM8550 init after SYSTEM mounts and before load_splash.
if [ -f /sysroot/etc/scarab-release ] && [ -x /sysroot/usr/bin/scarab-splash ]; then
    load_splash() {
        # Unsupported framebuffers simply wait for the regular Wayland intro.
        /sysroot/usr/bin/scarab-splash || :
    }
fi
