#include "support/ParserTest.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"

using namespace aniparse;
namespace api = aniparse::parsers::anilist;

namespace {
boost::json::value media_fixture() {
    return boost::json::parse(parsertest::read_fixture("anilist/fixtures/media.json"));
}
}

TEST_CASE("AniList wire models pass strict conversion and map both media kinds", "[anilist][json-models]") {
    auto decoded = api::decode_response<api::dto::MediaData<api::dto::Media>>(media_fixture(), json::Strict{});
    REQUIRE(decoded);
    REQUIRE(decoded->Media);
    const auto& media = *decoded->Media;
    REQUIRE(media.staff);
    REQUIRE(media.staff->edges.size() == 2);
    REQUIRE(media.staff->edges[0]);
    CHECK(media.staff->edges[0]->node.name.full == "Writer");
    REQUIRE(media.averageScore);
    CHECK(*media.averageScore == 85);

    const auto manga = api::media_to_info(media);
    CHECK(manga.id == "38");
    CHECK(manga.common.title == "Display");
    CHECK(manga.common.canonical_title == "Romaji");
    CHECK(manga.author.name == "Writer");
    CHECK(manga.artist.name == "Artist");
    CHECK(manga.total_chapters == 42);
    REQUIRE(manga.common.previews.size() == 1);
    CHECK(manga.common.previews[0].variants.size() == 2);
    REQUIRE(manga.common.rating);
    CHECK(manga.common.rating->score() == 8.5);
    REQUIRE(manga.common.tags.size() == 3);
    CHECK(manga.common.tags[0].ref == "Action");
    CHECK(manga.common.tags[2].ref.empty());

    const auto anime = api::anime_to_info(media);
    CHECK(anime.id == "38");
    CHECK(anime.total_episodes == 12);
    CHECK(anime.episode_duration == std::chrono::minutes(24));
    REQUIRE(anime.common.release_time);
    CHECK(anime.common.release_time->time == std::chrono::sys_days{std::chrono::year(2020)/4/5});
    REQUIRE(anime.common.external_ids.size() == 1);
    CHECK(anime.common.external_ids[0].kind == MediaKind::Anime);
}

TEST_CASE("AniList tolerates a broken staff credit but strict fixtures expose it", "[anilist][json-models]") {
    auto document = media_fixture();
    document.at("data").at("Media").at("staff").at("edges").at(0).at("node").at("name").at("full") = 42;
    auto normal = api::decode_response<api::dto::MediaData<api::dto::Media>>(document, nullptr);
    REQUIRE(normal.has_value());
    REQUIRE(normal->Media);
    REQUIRE(normal->Media->staff);
    REQUIRE(normal->Media->staff->edges.size() == 2);
    CHECK_FALSE(normal->Media->staff->edges[0]);
    auto info = api::media_to_info(*normal->Media);
    CHECK(info.author.name.empty());
    CHECK(info.artist.name == "Artist");
    CHECK(info.common.title == "Display");

    auto strict = api::decode_response<api::dto::MediaData<api::dto::Media>>(
        document, std::tuple{json::Strict{}, json::Diagnostics{}});
    REQUIRE_FALSE(strict.has_value());
    CHECK(strict.error().code == RequestErrorCode::UnexpectedResponse);
    CHECK(strict.error().message.find("$.data.Media.staff.edges[0].node.name.full") != std::string::npos);
    CHECK(boost::json::parse(strict.error().body) == document);
}

TEST_CASE("AniList strict conversion allows absent metadata but rejects broken required fields", "[anilist][json-models]") {
    const auto minimal = boost::json::parse(R"({"id":38,"title":{"english":"Title"},"staff":null})");
    auto model = boost::json::try_value_to<api::dto::Media>(minimal, json::Strict{});
    REQUIRE(model.has_value());
    CHECK_FALSE(model->staff);
    CHECK_FALSE(model->averageScore);
    for (const auto* field : {"id", "title"}) {
        auto missing = minimal;
        missing.as_object().erase(field);
        CHECK_FALSE(boost::json::try_value_to<api::dto::Media>(missing).has_value());
    }
    auto broken_title = minimal;
    broken_title.at("title").at("english") = 42;
    CHECK_FALSE(boost::json::try_value_to<api::dto::Media>(broken_title).has_value());
}

TEST_CASE("AniList checks GraphQL errors before decoding partial data", "[anilist][json-models]") {
    const auto document = boost::json::parse(R"({
        "errors":[{"message":"Rate limit exceeded","status":429}],"data":{"Media":{"id":"broken"}}
    })");
    auto decoded = api::decode_response<api::dto::MediaData<api::dto::Media>>(document);
    REQUIRE_FALSE(decoded);
    CHECK(decoded.error().code == RequestErrorCode::UnexpectedResponse);
    CHECK(decoded.error().message == "Rate limit exceeded");
    CHECK(boost::json::parse(decoded.error().body) == document);
}

TEST_CASE("AniList distinguishes absent and zero totals and scores", "[anilist][optional-metadata]") {
    api::dto::Media media;
    CHECK_FALSE(api::media_to_info(media).total_chapters);
    CHECK_FALSE(api::anime_to_info(media).total_episodes);
    CHECK_FALSE(api::media_to_info(media).common.rating);
    media.chapters = decltype(media.chapters){0};
    media.episodes = decltype(media.episodes){0};
    media.averageScore = decltype(media.averageScore){0};
    CHECK(api::media_to_info(media).total_chapters == 0);
    CHECK(api::anime_to_info(media).total_episodes == 0);
    const auto info = api::media_to_info(media);
    REQUIRE(info.common.rating);
    CHECK(info.common.rating->score() == 0);
}
