#include "game/cutscene.h"

#include "cached_options.h"
#include "color.h"
#include "cursesdef.h"
#include "debug.h"
#include "ime.h"
#include "input.h"
#include "output.h"
#include "sdltiles.h"
#include "translations.h"
#include "ui_manager.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <system_error>
#include <utility>

#if defined(TILES)
#    include "sdl/sdl_wrappers.h"
#endif

namespace {

#if defined(TILES)
struct loaded_image {
    SDL_Texture_Ptr texture;
    point size = point_zero;
};

auto load_scene_image(const std::string& path) -> loaded_image {
    if (path.empty()) { return {}; }
    try {
        const auto surface = load_image(path.c_str());
        auto texture = CreateTextureFromSurface(get_sdl_renderer(), surface);
        if (texture) { SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_LINEAR); }
        return {.texture = std::move(texture), .size = point(surface->w, surface->h)};
    } catch (const std::exception& err) {
        debugmsg("cutscene: %s", err.what());
        return {};
    }
}

auto draw_scene_image(const loaded_image& image) -> void {
    // The image covers the character grid without its knowledge, so remove the last one here.
    clear_sdl_display_buffer();
    const auto screen = get_sdl_display_buffer_size();
    const auto size = cutscene::fit_image(image.size, screen);
    if (!image.texture || !size) { return; }
    const auto dst = SDL_FRect{
        .x = static_cast<float>((screen.x - size->x) / 2),
        .y = static_cast<float>((screen.y - size->y) / 2),
        .w = static_cast<float>(size->x),
        .h = static_cast<float>(size->y)};
    RenderCopy(get_sdl_renderer(), image.texture, nullptr, &dst);
}
#endif

auto draw_caption(const std::string& text, const std::string& hint) -> void {
    if (text.empty()) { return; }
    const auto width = std::min(TERMX, FULL_SCREEN_WIDTH);
    const auto lines = foldstring(text, width - 4);
    const auto height = std::min(TERMY, static_cast<int>(lines.size()) + 2);
    const auto win = catacurses::newwin(height, width, point((TERMX - width) / 2, TERMY - height));
    werase(win);
    draw_border(win);
    fold_and_print(win, point(2, 1), width - 4, c_white, text);
    right_print(win, height - 1, 2, c_light_gray, hint);
    wnoutrefresh(win);
}

/// Mouse movement and loss of window focus also arrive as input.
auto is_deliberate(const input_event& evt) -> bool {
    return !(evt.type == input_event_t::mouse && evt.get_first_input() == MOUSE_MOVE)
        && !(evt.type == input_event_t::keyboard && evt.sequence.empty());
}

} // namespace

auto cutscene::is_inside(const std::string& directory, const std::string& path) -> bool {
    namespace fs = std::filesystem;
    // Compare the real locations, so that links and rooted paths cannot lead out of `directory`.
    auto directory_error = std::error_code{};
    auto path_error = std::error_code{};
    const auto real_directory =
        fs::weakly_canonical(fs::absolute(directory, directory_error), directory_error);
    const auto real_path = fs::weakly_canonical(fs::absolute(path, path_error), path_error);
    if (directory_error || path_error) { return false; }
    const auto relative = real_path.lexically_relative(real_directory);
    return !relative.empty() && *relative.begin() != "..";
}

auto cutscene::resolve_image_path(const std::string& root, const std::string& image)
    -> std::optional<std::string> {
    const auto path = (std::filesystem::path(root) / image).lexically_normal().generic_string();
    return is_inside(root, path) ? std::optional(path) : std::nullopt;
}

auto cutscene::fit_image(const point image_size, const point screen_size) -> std::optional<point> {
    if (image_size.x <= 0 || image_size.y <= 0 || screen_size.x <= 0 || screen_size.y <= 0) {
        return std::nullopt;
    }
    const auto scale = std::
        min(static_cast<double>(screen_size.x) / image_size.x,
            static_cast<double>(screen_size.y) / image_size.y);
    return point(std::max(1, static_cast<int>(std::lround(image_size.x * scale))),
                 std::max(1, static_cast<int>(std::lround(image_size.y * scale))));
}

auto cutscene::play(const std::vector<scene>& scenes) -> bool {
    if (test_mode || scenes.empty()) { return true; }

    const auto sentry = ime_sentry(ime_sentry::disable);
    // The default category also binds space to QUIT, which players press to continue.
    auto ctxt = input_context("CUTSCENE");
    ctxt.register_action("QUIT");
    ctxt.register_action("ANY_INPUT");
    // Mouse buttons
    ctxt.register_action("COORDINATE");

    auto skipped = false;
    {
        const auto* current = &scenes.front();
#if defined(TILES)
        auto image = loaded_image{};
#endif
        auto ui = ui_adaptor(ui_adaptor::disable_uis_below{});
        ui.on_screen_resize([](ui_adaptor& ui) { ui.position_from_window(catacurses::stdscr); });
        ui.position_from_window(catacurses::stdscr);
        ui.on_redraw([&](const ui_adaptor&) {
            catacurses::erase();
            wnoutrefresh(catacurses::stdscr);
#if defined(TILES)
            draw_scene_image(image);
#endif
            draw_caption(current->text, ctxt.get_desc("QUIT", _("Skip")));
        });

        for (const auto& next : scenes) {
            current = &next;
#if defined(TILES)
            image = load_scene_image(next.image);
#endif
            ui_manager::redraw();
            refresh_display();

            auto action = std::string{};
            do { action = ctxt.handle_input(); } while (!is_deliberate(ctxt.get_raw_input()));
            if (action == "QUIT") {
                skipped = true;
                break;
            }
        }
    }
#if defined(TILES)
    clear_sdl_display_buffer_before_redraw();
#endif
    return !skipped;
}
