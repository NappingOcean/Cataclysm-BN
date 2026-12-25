#include "catalua/catalua_sound.h"

#include "catalua/catalua_coord.h"
#include "catalua_luna_doc.h"
#include "catalua_sol.h"
#include "character.h"
#include "creature.h"
#include "debug.h"
#include "faction.h"
#include "game/monfaction.h"
#include "monster.h"
#include "sounds.h"
#include "units/sound.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

/// How far below the ambient volume a monster with normal hearing notices a sound, in mdB.
/// Matches the hearing threshold in sounds::process_sounds().
constexpr auto normal_hearing_below_ambient = 1000;

constexpr auto known_keys = std::to_array<std::string_view>(
    {"pos", "volume", "tile_range", "category", "description", "source", "sfx_id", "sfx_variant"});

auto make_error(const std::string& message) -> std::runtime_error {
    return std::runtime_error("make_sound: " + message);
}

/// Reads `volume` or `tile_range` and returns the volume in dB.
auto read_volume(const sol::table& opts) -> short {
    const auto volume = opts.get<sol::object>("volume");
    const auto tile_range = opts.get<sol::object>("tile_range");
    if (volume.valid() == tile_range.valid()) {
        throw make_error("set exactly one of `volume` and `tile_range`");
    }
    if (volume.valid()) {
        if (!volume.is<units::sound>()) {
            throw make_error("`volume` must be a Sound, e.g. Sound.from_decibel( 60 )");
        }
        const auto max_volume = static_cast<int>(mdBspl_to_dBspl(MAXIMUM_VOLUME_ATMOSPHERE));
        return static_cast<short>(
            std::clamp(units::to_decibel(volume.as<units::sound>()), 0, max_volume));
    }
    const auto tiles = tile_range.get_type() == sol::type::number ? tile_range.as<double>() : 0.0;
    // Negated so that NaN fails too.
    if (!(tiles >= 1.0)) { throw make_error("`tile_range` must be a number of 1 or more"); }
    return cata::detail::open_field_volume_for_range(tiles);
}

auto read_category(const sol::table& opts) -> sounds::sound_t {
    const auto value = opts.get<sol::object>("category");
    const auto index = value.get_type() == sol::type::number ? value.as<int>() : -1;
    if (index < 0 || index >= static_cast<int>(sounds::sound_t::_LAST)) {
        throw make_error("`category` must be a SoundCategory");
    }
    return static_cast<sounds::sound_t>(index);
}

auto read_string(const sol::table& opts, const std::string& key, const std::string& fallback)
    -> std::string {
    const auto value = opts.get<sol::object>(key);
    if (!value.valid()) { return fallback; }
    if (value.get_type() != sol::type::string) {
        throw make_error("`" + key + "` must be a string");
    }
    return value.as<std::string>();
}

/// Marks `source` as the creature that made the sound, together with its factions.
auto set_source(sound_event& se, const Creature& source) -> void {
    se.from_player = source.is_avatar();
    se.from_npc = source.is_npc();
    se.from_monster = source.is_monster();
    if (const auto* const mon = source.as_monster()) {
        se.monfaction = mon->faction.id();
    } else if (const auto* const who = source.as_character()) {
        if (const auto* const fac = who->get_faction()) {
            se.faction = fac->id;
            se.monfaction = fac->mon_faction;
        }
    }
}

/// Returns how many dB a sound of `volume` dB loses over `tiles` tiles in a straight line.
/// map::flood_fill_sound() counts the tile next to the source as distance 2, so the loss inside the
/// flood radius is 20 * log10( tiles + 1 ). Outside of it, svol_at() adds the loss from the radius
/// to the listener.
auto open_field_loss(const short volume, const double tiles) -> double {
    const auto radius = static_cast<double>(get_flood_radius_by_enum(get_flood_dist_enum(volume)));
    const auto flooded = std::min(tiles, radius);
    return 20.0 * (std::log10(flooded + 1.0) + std::log10(tiles / flooded));
}

} // namespace

auto cata::detail::open_field_volume_for_range(const double tiles) -> short {
    const auto threshold =
        (AMBIENT_VOLUME_ABOVEGROUND - normal_hearing_below_ambient) * mdBspl_to_dBspl_coeff;
    const auto max_volume = mdBspl_to_dBspl(MAXIMUM_VOLUME_ATMOSPHERE);
    // A louder sound has a larger flood radius, which changes the loss. Try each volume in turn.
    for (auto volume = static_cast<short>(threshold); volume < max_volume; ++volume) {
        if (volume - open_field_loss(volume, tiles) >= threshold) { return volume; }
    }
    return max_volume;
}

auto cata::detail::sound_event_from_lua(const sol::table& opts) -> sound_event {
    for (const auto& [key, value] : opts) {
        const auto name =
            key.get_type() == sol::type::string ? key.as<std::string>() : "<non-string>";
        if (!std::ranges::contains(known_keys, name)) {
            debugmsg("make_sound: unknown key %s", name);
        }
    }

    const auto pos = opts.get<sol::object>("pos");
    if (!pos.is<tripoint_bub_ms>()) { throw make_error("`pos` must be a TripointBubMs"); }

    auto se = sound_event{
        .volume = read_volume(opts),
        .origin = pos.as<tripoint_bub_ms>(),
        .category = read_category(opts),
        .description = read_string(opts, "description", ""),
        .id = read_string(opts, "sfx_id", ""),
        .variant = read_string(opts, "sfx_variant", "default"),
    };
    if (se.description.empty()) { throw make_error("`description` must be a non-empty string"); }
    // Monsters ignore movement noises of their own faction.
    se.movement_noise = se.category == sounds::sound_t::movement;

    const auto source = opts.get<sol::object>("source");
    if (source.valid()) {
        if (!source.is<Creature>()) { throw make_error("`source` must be a Creature"); }
        set_source(se, source.as<const Creature&>());
    }
    return se;
}
