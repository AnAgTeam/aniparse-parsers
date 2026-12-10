#include "catch_amalgamated.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace aniparse;

TEST_CASE("Compile-time parser artwork preserves bytes and catalog metadata", "[images][embedded]") {
    constexpr auto image = parsers::detail::parser_artwork("kitsu/assets/icon.png");
    const auto path = std::filesystem::path(ANIPARSE_PARSERS_TESTS_DIR).parent_path()
        / "src/parsers/kitsu/assets/icon.png";
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file.good());
    const std::vector<unsigned char> expected{std::istreambuf_iterator<char>(file), {}};
    CHECK(std::ranges::equal(image.bytes, std::as_bytes(std::span{expected})));
    const auto catalogs = parsers::KitsuParser{}.catalogs();
    REQUIRE(catalogs.size() == 2);
    for (const auto& catalog : catalogs) {
        REQUIRE(catalog.icon);
        const auto& embedded = std::get<EmbeddedImage>(*catalog.icon);
        CHECK(embedded.bytes.data() == image.bytes.data());
        CHECK(embedded.bytes.size() == image.bytes.size());
        CHECK(embedded.mime_type == "image/png");
    }
}
