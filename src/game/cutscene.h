#pragma once

#include "math/point.h"

#include <optional>
#include <string>
#include <vector>

namespace cutscene {

/// One page of a cutscene. Either part may be empty.
struct scene {
    /// Path of the image file. Only the tiles build shows it.
    std::string image;
    /// Caption at the bottom of the screen. May have color tags.
    std::string text;
};

/// Whether `path` is in `directory` after following links.
auto is_inside(const std::string& directory, const std::string& path) -> bool;

/// Returns the path of `image` inside the directory `root`, or nothing if it is outside of `root`.
auto resolve_image_path(const std::string& root, const std::string& image)
    -> std::optional<std::string>;

/// Returns the largest size that shows the whole image on the screen without distortion.
auto fit_image(point image_size, point screen_size) -> std::optional<point>;

/// Shows the scenes in order and waits for a key or a click after each one.
/// Returns false if the player skipped the rest.
auto play(const std::vector<scene>& scenes) -> bool;

} // namespace cutscene
