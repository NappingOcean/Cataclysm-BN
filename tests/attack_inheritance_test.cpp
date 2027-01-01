#include "catch/catch.hpp"
#include "item.h"
#include "itype.h"
#include "state_helpers.h"

#include <string>

/// Checks that "delete" removes inherited attacks from an item that uses "copy-from".
/// Each test hammer copies the hammer with the attacks BASH and THRUST, and deletes some of them.
TEST_CASE("copy-from items can delete inherited attacks", "[item][multiattack]") {
    clear_all_state();
    const auto attacks_of = [](const std::string& id) {
        return item::spawn_temporary(id)->type->attacks;
    };

    SECTION("only the listed attack is deleted, and an unknown ID is ignored") {
        const auto attacks = attacks_of("test_lucern_hammer_no_bash");
        REQUIRE(attacks.size() == 1);
        REQUIRE(attacks.contains("THRUST"));
        CHECK(attacks.at("THRUST").damage.type_damage(DT_STAB) == 45);
    }

    SECTION("the automatic attack comes back when no attacks remain") {
        const auto attacks = attacks_of("test_lucern_hammer_no_attacks");
        REQUIRE(attacks.size() == 1);
        REQUIRE(attacks.contains("DEFAULT"));
        CHECK(attacks.at("DEFAULT").to_hit == 1);
        CHECK(attacks.at("DEFAULT").damage.type_damage(DT_BASH) == 1);
    }

    SECTION("a deleted attack can be defined again without the old values") {
        const auto attacks = attacks_of("test_lucern_hammer_new_bash");
        REQUIRE(attacks.size() == 2);
        REQUIRE(attacks.contains("BASH"));
        REQUIRE(attacks.contains("THRUST"));
        CHECK(attacks.at("BASH").damage.type_damage(DT_BASH) == 10);
        // The deleted attack had a to-hit bonus of 1
        CHECK(attacks.at("BASH").to_hit == 0);
    }
}
