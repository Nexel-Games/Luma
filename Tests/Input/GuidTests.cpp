#include <catch2/catch_test_macros.hpp>

#include <unordered_set>

#include "Luma/Input/Core/Guid.h"

using namespace Luma::Input;

TEST_CASE("Guid generates distinct valid values", "[input][guid]") {
    std::unordered_set<Guid> seen;
    for (int i = 0; i < 1000; ++i) {
        const Guid g = Guid::Generate();
        CHECK(g.IsValid());
        CHECK(seen.insert(g).second);  // no collision
    }
}

TEST_CASE("Guid round-trips through canonical string", "[input][guid]") {
    const Guid g = Guid::Generate();
    const std::string s = g.ToString();
    CHECK(s.size() == 36);
    CHECK(s[8] == '-');
    CHECK(s[13] == '-');
    CHECK(s[18] == '-');
    CHECK(s[23] == '-');
    CHECK(Guid::FromString(s) == g);
}

TEST_CASE("Guid::FromString rejects malformed input", "[input][guid]") {
    CHECK_FALSE(Guid::FromString("").IsValid());
    CHECK_FALSE(Guid::FromString("not-a-guid").IsValid());
    CHECK_FALSE(Guid::FromString("00000000-0000-0000-0000-00000000000").IsValid());  // short
    CHECK_FALSE(Guid::FromString("zzzzzzzz-0000-0000-0000-000000000000").IsValid());  // non-hex
}

TEST_CASE("Guid invalid (zero) guid", "[input][guid]") {
    const Guid zero;
    CHECK_FALSE(zero.IsValid());
    CHECK(zero.ToString() == "00000000-0000-0000-0000-000000000000");
}

TEST_CASE("Guid::FromKey is deterministic and stable", "[input][guid]") {
    const Guid a = Guid::FromKey("player-map");
    const Guid b = Guid::FromKey("player-map");
    const Guid c = Guid::FromKey("vehicle-map");
    CHECK(a == b);
    CHECK(a != c);
    CHECK(a.IsValid());
    CHECK(Guid::FromString(a.ToString()) == a);
}
