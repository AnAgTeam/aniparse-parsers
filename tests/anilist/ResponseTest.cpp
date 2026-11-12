#include "CoroTest.hpp"
#include "support/ParserTest.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"

using namespace aniparse;

CORO_TEST_CASE("AniList getters inherit the JSON validation policy of the parser build", "[anilist][json-models][json-policy]") {
    auto document = boost::json::parse(parsertest::read_fixture("anilist/fixtures/media.json"));
    document.at("data").at("Media").at("averageScore") = "invalid";
    document.at("data").at("Media").at("staff").at("edges").at(0).at("node").at("name").at("full") = 42;
    parsers::AniListParser parser;
    auto mock = parsertest::make_mock(boost::json::serialize(document));
    auto context = parsertest::context_over<parsers::AniListParser>(mock);
    auto root = parser.make_catalog_getter("main");
    auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Manga);
    REQUIRE(entry);
    // load_info is compiled in the parser library; the test passes no JSON flags.
    auto info = co_await entry->manga->load_info(context);
#if defined(ANIPARSE_JSON_STRICT) && ANIPARSE_JSON_STRICT
    REQUIRE_FALSE(info);
    CHECK(info.error().code == RequestErrorCode::UnexpectedResponse);
#if ANIPARSE_JSON_DIAGNOSTICS
    CHECK(info.error().message.find("$.data.Media.staff.edges[0].node.name.full") != std::string::npos);
#endif
#else
    REQUIRE(info);
    CHECK(info->id == "38");
    CHECK(info->common.title == "Display");
    CHECK_FALSE(info->common.rating);
    CHECK(info->author.name.empty());
    CHECK(info->artist.name == "Artist");
#endif
}

CORO_TEST_CASE("AniList malformed pages fail rather than appearing empty or shifting offsets", "[anilist][json-models]") {
    parsers::AniListParser parser;
    auto root = parser.make_catalog_getter("main");
    for (const auto* body : {
            R"({})", R"({"data":null})", R"({"data":{"Page":{}}})",
            R"({"data":{"Page":{"media":null}}})",
            R"({"data":{"Page":{"media":[],"pageInfo":{"total":-1}}}})",
            R"({"data":{"Page":{"media":[],"pageInfo":{"total":"2"}}}})",
            R"({"data":{"Page":{"media":[{"id":1,"type":"MANGA","title":{}},null]}}})",
            R"({"data":{"Page":{"media":[{"id":0,"type":"MANGA","title":{}}]}}})",
            R"({"data":{"Page":{"media":[{"id":4294967297,"type":"MANGA","title":{}}]}}})",
            R"({"data":{"Page":{"media":[{"id":1,"type":"UNKNOWN","title":{}}]}}})"}) {
        CAPTURE(body);
        auto mock = parsertest::make_mock(body);
        auto context = parsertest::context_over<parsers::AniListParser>(mock);
        auto result = co_await root->latest(context, {.limit = 1});
        REQUIRE_FALSE(result);
        CHECK(result.error().code == RequestErrorCode::UnexpectedResponse);
        CHECK_FALSE(result.error().body.empty());
    }
    auto mock = parsertest::make_mock(R"({"data":{"Page":{"media":[],"pageInfo":{"total":null}}}})");
    auto context = parsertest::context_over<parsers::AniListParser>(mock);
    auto empty = co_await root->latest(context, {.from = PagePosition{2, 30}});
    REQUIRE(empty);
    CHECK(empty->results.empty());
    CHECK_FALSE(empty->next);
}

CORO_TEST_CASE("AniList distinguishes absent media from invalid identity and schema", "[anilist][json-models]") {
    parsers::AniListParser parser;
    auto root = parser.make_catalog_getter("main");
    auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Anime);
    REQUIRE(entry);
    for (const auto* body : {
            R"({"data":{"Media":{}}})",
            R"({"data":{"Media":{"id":"38","title":{}}}})",
            R"({"data":{"Media":{"id":39,"title":{}}}})",
            R"({"data":{"Media":{"id":38,"title":42}}})"}) {
        CAPTURE(body);
        auto mock = parsertest::make_mock(body);
        auto context = parsertest::context_over<parsers::AniListParser>(mock);
        auto result = co_await entry->anime->load_info(context);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == RequestErrorCode::UnexpectedResponse);
    }
    auto mock = parsertest::make_mock(R"({"data":{"Media":null}})");
    auto context = parsertest::context_over<parsers::AniListParser>(mock);
    auto absent = co_await entry->anime->load_info(context);
    REQUIRE_FALSE(absent);
    CHECK(absent.error().code == RequestErrorCode::NotFound);
}


CORO_TEST_CASE("AniList value propagation preserves transport errors through metadata helpers", "[anilist][request-task]") {
    parsers::AniListParser parser;
    auto root = parser.make_catalog_getter("main");
    auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Anime);
    REQUIRE(entry);
    for (const auto code : {RequestErrorCode::Cancelled, RequestErrorCode::RateLimited}) {
        const RequestError expected{code, "upstream failure details", 429, "original diagnostic body"};
        auto mock = std::make_shared<parsertest::CannedClientMock>(unexpected(expected));
        auto context = parsertest::context_over<parsers::AniListParser>(mock);
        auto result = co_await entry->anime->load_info(context);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == expected.code);
        CHECK(result.error().message == expected.message);
        CHECK(result.error().http_status == expected.http_status);
        CHECK(result.error().body == expected.body);
    }
}
