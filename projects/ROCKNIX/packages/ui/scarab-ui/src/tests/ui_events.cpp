// Run the real SDL event loop with a temporary library and no physical controller.
#include <SDL.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unistd.h>

int scarab_main(int, char**);
int main() {
    namespace fs = std::filesystem;
    char tmp[] = "/tmp/scarab-ui-XXXXXX";
    if (!mkdtemp(tmp)) return 1;
    fs::path root(tmp);
    fs::create_directories(root / "internal/My Collection");
    setenv("SCARAB_INTERNAL_ROOT", (root / "internal").c_str(), 1);
    fs::create_directory(root / "ports");
    std::ofstream(root / "ports/test.sh") << "exit 7\n";
    auto state = (root / "state.ini").string();
    std::string args[] = {"scarab-ui", "--roms-dir", tmp, "--state-file", state, "--windowed"};
    char* argv[6];
    for (int i = 0; i < 6; ++i) argv[i] = args[i].data();
    auto input = std::thread([] {
        SDL_Delay(800);
        auto press = [](SDL_Keycode key) {
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = key;
            SDL_PushEvent(&event);
            SDL_Delay(80);
        };
        // From PS2 (3) to Ports (23), wrap backwards.
        for (int i = 0; i < 4; ++i) press(SDLK_LEFT);
        press(SDLK_RETURN);
        press(SDLK_y);
        press(SDLK_RETURN);
        press(SDLK_x);
        SDL_Delay(600);
        press(SDLK_y);
        press(SDLK_r);
        press(SDLK_m);
        for (int i = 0; i < 3; ++i) press(SDLK_DOWN);
        press(SDLK_RETURN);
        press(SDLK_RIGHT);
        press(SDLK_DOWN);
        press(SDLK_RETURN);
        for (int i = 0; i < 3; ++i) press(SDLK_DOWN);
        press(SDLK_RETURN);
        press(SDLK_x); // choose a custom Switch folder
        press(SDLK_DOWN);
        press(SDLK_RETURN); // shared storage
        press(SDLK_DOWN);
        press(SDLK_RETURN); // My Collection
        press(SDLK_RETURN); // use this folder
        press(SDLK_AC_BACK);
        SDL_Delay(350);
        auto pad = [](unsigned char button) {
            SDL_Event ev{};
            ev.type = SDL_CONTROLLERBUTTONDOWN;
            ev.cbutton.button = button;
            SDL_PushEvent(&ev);
            SDL_Delay(100);
        };
        for (int i=0;i<4;++i) press(SDLK_DOWN);
        press(SDLK_RETURN);
        pad(SDL_CONTROLLER_BUTTON_A);
        pad(SDL_CONTROLLER_BUTTON_B);
        pad(SDL_CONTROLLER_BUTTON_B); // factory back inside remapping
        pad(SDL_CONTROLLER_BUTTON_A); // mapped Back closes menu
        pad(SDL_CONTROLLER_BUTTON_B); // mapped Confirm opens list
        press(SDLK_F10);
    });
    int rc = scarab_main(6, argv);
    input.join();
    std::ifstream file(state);
    std::string saved((std::istreambuf_iterator<char>(file)), {});
    assert(saved.find("folder:switch=" + (root/"internal/My Collection").string() + "\n") != std::string::npos);
    assert(saved.find("buttons=1023456789\n") != std::string::npos);
    assert(rc == 0 && saved.find("fav:ports_") != std::string::npos);
    assert(saved.find("=0\n") != std::string::npos);
    assert(saved.find("appearance=black") != std::string::npos);
    assert(saved.find("fontPercent=110\n") != std::string::npos);
    assert(saved.find("internalRoms=1\n") != std::string::npos);
    assert(saved.find("hide:switch=1\n") != std::string::npos);
    assert(saved.find("plays:") == std::string::npos);
    fs::remove_all(root);
    std::cout << "SDL scan, favorite removal and failed launch passed\n";
}
