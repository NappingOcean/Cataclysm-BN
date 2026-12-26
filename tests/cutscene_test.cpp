#include "../src/game/cutscene.h"
#include "catalua/catalua_impl.h"
#include "catalua_sol.h"
#include "catch/catch.hpp"

#include <string>

/// Checks that a cutscene image is always completely visible and keeps its proportions.
/// A wide image must be limited by the screen width and a tall one by the height, because the
/// loading screen code, which only looks at the height, cuts off the sides of wide images.
TEST_CASE("cutscene_image_fits_the_screen", "[cutscene]") {
    CHECK(cutscene::fit_image(point(2000, 500), point(1000, 800)) == point(1000, 250));
    CHECK(cutscene::fit_image(point(500, 2000), point(1000, 800)) == point(200, 800));
    CHECK(cutscene::fit_image(point(100, 80), point(1000, 800)) == point(1000, 800));
    CHECK_FALSE(cutscene::fit_image(point_zero, point(1000, 800)).has_value());
    CHECK_FALSE(cutscene::fit_image(point(100, 80), point_zero).has_value());
}

/// Checks that a mod can only name images inside its own directory.
/// Paths are given as a mod author writes them, including ones that leave the directory.
TEST_CASE("cutscene_image_path_stays_in_the_mod", "[cutscene]") {
    CHECK(cutscene::resolve_image_path("data/mods/a/", "img/1.png") == "data/mods/a/img/1.png");
    CHECK(cutscene::resolve_image_path("data/mods/a", "img/../1.png") == "data/mods/a/1.png");
    CHECK_FALSE(cutscene::resolve_image_path("data/mods/a", "../b/1.png").has_value());
    CHECK_FALSE(cutscene::resolve_image_path("data/mods/a", "/1.png").has_value());
#if defined(_WIN32)
    CHECK_FALSE(cutscene::resolve_image_path("data/mods/a", "C:/1.png").has_value());
    CHECK_FALSE(cutscene::resolve_image_path("data/mods/a", "C:1.png").has_value());
#endif
}

/// Checks the real gapi.play_cutscene binding, which lets a mod show only its own images.
/// The binding finds the mod by the file name of the calling script, so each call here runs under a
/// chosen name. The `bn` mod is in data/json. Tests have no screen, so a valid cutscene returns
/// true at once. Anything else must give a Lua error that names the problem.
TEST_CASE("lua_play_cutscene_uses_images_of_the_calling_mod", "[cutscene][lua]") {
    auto lua = make_lua_state();
    const auto run_from = [&](const std::string& script, const std::string& args) -> std::string {
        return lua.safe_script(
            "local ok, res = pcall(gapi.play_cutscene, " + args + ") return tostring(res)", script);
    };
    const auto in_mod = std::string("@data/json/main.lua");
    const auto own_image = std::string(R"({ scenes = { { image = "ascii_arts.json" } } })");

    CHECK(run_from(in_mod, own_image) == "true");
    CHECK_THAT(run_from(in_mod, R"({ scenes = { { image = "missing.png" } } })"),
               Catch::Contains("no image `missing.png` in mod `bn`"));
    // This file exists, but another mod has it.
    CHECK_THAT(run_from(in_mod, R"({ scenes = { { image = "../mods/gunchair/modinfo.json" } } })"),
               Catch::Contains("no image"));

    // Code outside of mods, such as the Lua console, has no images but can show captions.
    CHECK_THAT(run_from("console input", own_image), Catch::Contains("only a script of a mod"));
    CHECK(run_from("console input", R"({ scenes = { { text = "a" } } })") == "true");

    CHECK_THAT(run_from(in_mod, "{}"), Catch::Contains("`scenes` must be"));
    CHECK_THAT(run_from(in_mod, R"({ scenes = { "a" } })"), Catch::Contains("`scenes` must be"));
}
