/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "TestServices.hpp"
#include "CoroTest.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "support/ParserTest.hpp"
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/DefaultParsers.hpp"
#include "aniparse/parsers/danbooru/DanbooruParser.hpp"
#include "aniparse/parsers/gelbooru/GelbooruParser.hpp"
#include "aniparse/source/ParserStore.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/parsers/demo/DemoParser.hpp"

#include <set>

using namespace aniparse;

CORO_TEST_CASE("Kitsu native catalog preserves preview pagination and stored identity", "[content-catalog]") {
    parsers::KitsuParser parser;
    auto mock = parsertest::make_mock(R"({
        "data": [{"type":"manga","id":"38","attributes":{
            "canonicalTitle":"Fixture title","posterImage":{"original":"https://example.org/card.jpg"}
        }}],"meta":{"count":17}
    })");
    auto context = parser.make_profile("main")->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("main");
    REQUIRE(root);
    auto found = co_await root->search(context, {.query = "Fixture"}, {.from = OffsetPosition{4}, .limit = 1});
    REQUIRE(found);
    REQUIRE(found->results.size() == 1);

    CHECK(found->next.has_value());
    CHECK(found->total_count == 17);
    auto& entry = found->results.front();
    REQUIRE(entry.manga);
    CHECK_FALSE(entry.anime);
    REQUIRE(entry.manga->preview_info());
    CHECK(entry.manga->preview_info()->id == "38");
    auto preview = entry.preview_info();
    REQUIRE(preview);
    CHECK(preview->title == "Fixture title");
    REQUIRE(preview->previews.size() == 1);
    CHECK(preview->previews.front().variants.front().url == "https://example.org/card.jpg");
    auto data = co_await entry.manga->serialize();
    REQUIRE(data);
    auto restored = co_await root->from_serialized(*data, MediaKind::Manga);
    REQUIRE(restored);
    REQUIRE(restored->manga);
    CHECK_FALSE(restored->preview_info());
    auto serialized_again = co_await restored->manga->serialize();
    REQUIRE(serialized_again);
    CHECK(serialized_again->url == data->url);
    CHECK(serialized_again->params == data->params);

    mock->request = std::monostate{};
    CHECK_FALSE(parser.make_catalog_getter("unknown"));
    CHECK(std::holds_alternative<std::monostate>(mock->request));
    auto latest = co_await root->latest(context, {.from = OffsetPosition{4}, .limit = 1});
    REQUIRE(latest);
    CHECK(latest->results.size() == 1);
}

TEST_CASE("Public metadata sources expose their declared catalog contracts", "[content-catalog]") {
    parsers::KitsuParser kitsu;
    parsers::AniListParser anilist;
    std::vector<Parser*> sources{&kitsu, &anilist};
#ifdef ANIPARSE_TEST_WITH_DEMO
    parsers::demo::DemoParser demo;
    sources.push_back(&demo);
#endif
    for (Parser* parser : sources) {
        const auto catalogs = parser->catalogs();
        REQUIRE_FALSE(catalogs.empty());
        for (const auto& catalog : catalogs) {
            auto root = parser->make_catalog_getter(catalog.id);
            REQUIRE(root);
            CHECK(root->info().id == catalog.id);
            CHECK(root->info().kinds == catalog.kinds);
            CHECK((root->info().kinds.has(catalog_kinds::manga) || root->info().kinds.has(catalog_kinds::anime)));
            CHECK(root->info().capabilities.reading == catalog.capabilities.reading);
        }
    }
}

TEST_CASE("Metadata source URL routing supplies a declared catalog ID", "[content-catalog]") {
    ParserStore store;
    auto parser = std::make_shared<parsers::KitsuParser>();
    store.add_parser(parser);
    auto route = store.route_url("https://kitsu.io/manga/38");
    REQUIRE(route);
    REQUIRE(route->catalog_id);
    CHECK(*route->catalog_id == "main");
    auto root = route->parser->make_catalog_getter(*route->catalog_id);
    REQUIRE(root);
    CHECK(root->info().kinds.has(catalog_kinds::manga));
    auto anime_route = store.route_url("https://kitsu.io/anime/38");
    REQUIRE(anime_route);
    CHECK(anime_route->catalog_id == "anime");
}

TEST_CASE("Source work keys survive mapping without numeric narrowing", "[content-catalog]") {
    for (const std::string key : {"some-title", "00038", "18446744073709551616"}) {
        const boost::json::object resource{
            {"id", key}, {"attributes", boost::json::object{{"canonicalTitle", "Fixture title"}}}
        };
		CHECK(parsers::kitsu::media_to_preview(boost::json::value_to<parsers::kitsu::dto::Resource>(boost::json::value(resource))).id == key);
		CHECK(parsers::kitsu::media_to_info(boost::json::value_to<parsers::kitsu::dto::Resource>(boost::json::value(resource))).id == key);
	}

	CHECK(parsers::kitsu::media_to_preview({}).id.empty());
    CHECK(parsers::anilist::media_to_preview({}).id.empty());
    CHECK(parsers::anilist::media_to_info({}).id.empty());

    const boost::json::value media{{"id", std::int64_t{4294967297}}, {"title", boost::json::object{}}};
    CHECK(parsers::anilist::media_to_preview(boost::json::value_to<parsers::anilist::dto::MediaPreview>(media)).id == "4294967297");
    CHECK(parsers::anilist::media_to_info(boost::json::value_to<parsers::anilist::dto::Media>(media)).id == "4294967297");
}

TEST_CASE("Registered parser profiles and catalogs preserve declared identities", "[registry][profiles]") {
    ParserStore store;
    REQUIRE_NOTHROW(parsers::emplace_default_parsers(store));
    const auto registered = store.parsers();
    REQUIRE_FALSE(registered.empty());
    std::set<std::string> parser_ids;
    for (const auto& parser : registered) {
        REQUIRE(parser);
        const std::string parser_id = parser->identifier();
        INFO("parser: " << parser_id);
        REQUIRE_FALSE(parser_id.empty());
        CHECK(parser_ids.insert(parser_id).second);
        CHECK(store.find_by_key(parser_id) == parser);

        const auto profiles = parser->profiles();
        REQUIRE_FALSE(profiles.empty());
        std::set<std::string> profile_ids;
        for (const auto& descriptor : profiles) {
            INFO("profile: " << descriptor.id);
            REQUIRE_FALSE(descriptor.id.empty());
            CHECK(profile_ids.insert(descriptor.id).second);
            auto profile = parser->make_profile(descriptor.id);
            REQUIRE(profile);
            CHECK(profile->parser_id() == parser_id);
            CHECK(profile->info().id == descriptor.id);
            CHECK(profile->info().name == descriptor.name);
            auto another = parser->make_profile(descriptor.id);
            REQUIRE(another);
            CHECK(profile.get() != another.get());
            auto config = profile->make_session(test_services()).config();
            auto another_config = profile->make_session(test_services()).config();
            REQUIRE(config);
            REQUIRE(another_config);
            CHECK(config != another_config);
        }

        const auto catalogs = parser->catalogs();
        std::set<std::string> catalog_ids;
        for (const auto& descriptor : catalogs) {
            INFO("catalog: " << descriptor.id);
            REQUIRE_FALSE(descriptor.id.empty());
            CHECK(catalog_ids.insert(descriptor.id).second);
            REQUIRE(profile_ids.contains(descriptor.profile_id));
            auto root = parser->make_catalog_getter(descriptor.id);
            REQUIRE(root);
            CHECK(root->info().id == descriptor.id);
            CHECK(root->info().name == descriptor.name);
            CHECK(root->info().profile_id == descriptor.profile_id);
            CHECK(root->info().kinds == descriptor.kinds);
            auto another = parser->make_catalog_getter(descriptor.id);
            REQUIRE(another);
            CHECK(root.get() != another.get());
        }
    }
}

TEST_CASE("Booru profiles retain their site's mirrors and credential model", "[profiles][Danbooru][Gelbooru]") {
    auto anonymous = parsers::DanbooruParser{}.make_profile(default_profile_id);
    auto credentialed = parsers::GelbooruParser{}.make_profile(default_profile_id);
    REQUIRE(anonymous);
    REQUIRE(credentialed);
    REQUIRE(anonymous->mirrors().size() == 1);
    REQUIRE(credentialed->mirrors().size() == 1);
    CHECK(anonymous->mirrors().front() == "https://danbooru.donmai.us");
    CHECK(credentialed->mirrors().front() == "https://gelbooru.com");
    CHECK(anonymous->auth_keys().url_params.empty());
    const auto keys = credentialed->auth_keys();
    CHECK(std::set<std::string>(keys.url_params.begin(), keys.url_params.end())
          == std::set<std::string>{"api_key", "user_id"});
}

TEST_CASE("Image source URLs route without a legacy content-type hint", "[routing][Danbooru][Gelbooru]") {
    ParserStore store;
    parsers::emplace_default_parsers(store);
    for (const auto& url : {"https://danbooru.donmai.us/posts/123",
                            "https://gelbooru.com/index.php?page=post&s=view&id=123"}) {
        INFO(url);
        auto route = store.route_url(url);
        REQUIRE(route);
        CHECK_FALSE(route->catalog_id);
        CHECK_FALSE(route->parser->suggest_catalog(route->url));
        CHECK(route->parser->make_images_getter() != nullptr);
    }
    CHECK_FALSE(store.route_url("https://danbooru.donmai.us/not-a-post"));
}

TEST_CASE("Title forms and cover sizes survive public source mapping", "[media-model]") {
    SECTION("AniList groups cover sizes and retains native names and synonyms") {
        const auto media = boost::json::parse(R"({
            "id":123, "title":{"english":"Display","romaji":"Romaji","native":"日本語"},
            "synonyms":["Alias","Alias","Display","Romaji","",null],
            "coverImage":{"extraLarge":"https://example.org/full.jpg",
                          "large":"https://example.org/full.jpg",
                          "medium":"https://example.org/small.jpg"}
        })");
        auto info = parsers::anilist::media_to_info(boost::json::value_to<parsers::anilist::dto::Media>(media));
        CHECK(info.common.title == "Display");
        CHECK(info.common.canonical_title == "Romaji");
        REQUIRE(info.common.alternative_titles.size() == 2);
        CHECK(info.common.alternative_titles[0].title == "日本語");
        CHECK(info.common.alternative_titles[0].label == "native");
        CHECK(info.common.alternative_titles[1].title == "Alias");
        CHECK_FALSE(info.common.alternative_titles[1].label);
        REQUIRE(info.common.previews.size() == 1);
        const auto& variants = info.common.previews.front().variants;
        REQUIRE(variants.size() == 2);
        CHECK(variants[0].url == "https://example.org/full.jpg");
        CHECK(variants[1].url == "https://example.org/small.jpg");
        CHECK_FALSE(variants[0].size);
    }
    SECTION("Kitsu preserves labels, abbreviations and reported dimensions") {
        const auto resource = boost::json::parse(R"({
            "id":"38", "attributes":{
                "canonicalTitle":"Display",
                "titles":{"en":"Display","en_jp":"Romaji","ja_jp":"日本語"},
                "abbreviatedTitles":["Short","Short","Display"],
                "posterImage":{
                    "original":"https://example.org/full.jpg",
                    "large":"https://example.org/large.jpg", "medium":null,
                    "tiny":"https://example.org/tiny.jpg",
                    "meta":{"dimensions":{
                        "original":{"width":1200,"height":1800},
                        "large":{"width":600,"height":900},
                        "tiny":{"width":0,"height":90}
                    }}
                }
            }
        })").as_object();
		auto info           = parsers::kitsu::media_to_preview(boost::json::value_to<parsers::kitsu::dto::Resource>(boost::json::value(resource)));
		CHECK(info.common.canonical_title == "Romaji");
		REQUIRE(info.common.alternative_titles.size() == 2);
        CHECK(info.common.alternative_titles[0].title == "日本語");
        CHECK(info.common.alternative_titles[0].label == "ja_jp");
        CHECK(info.common.alternative_titles[1].title == "Short");
        CHECK(info.common.alternative_titles[1].label == "Abbreviation");
        REQUIRE(info.common.previews.size() == 1);
        const auto& variants = info.common.previews.front().variants;
        REQUIRE(variants.size() == 3);
        REQUIRE(variants[0].size);
        CHECK(variants[0].size->width == 1200);
        REQUIRE(variants[1].size);
        CHECK(variants[1].size->height == 900);
        CHECK_FALSE(variants[2].size);
    }
    SECTION("Missing metadata leaves both lists empty") {
        auto info = parsers::anilist::media_to_preview({});
        CHECK_FALSE(info.common.canonical_title);
        CHECK(info.common.alternative_titles.empty());
        CHECK(info.common.previews.empty());
        auto aliases = parsers::anilist::media_to_preview(
            boost::json::value_to<parsers::anilist::dto::MediaPreview>(
                boost::json::parse(R"({"id":1,"title":{},"synonyms":["Alias"]})")));
        REQUIRE(aliases.common.alternative_titles.size() == 1);
        CHECK(aliases.common.alternative_titles.front().title == "Alias");
    }
}

CORO_TEST_CASE("Kitsu getter propagates model errors and honors the build conversion policy", "[content-catalog][json-model]") {
	parsers::KitsuParser parser;
	auto mock    = parsertest::make_mock(R"({"data":[{"id":38}]})");
	auto profile = parser.make_profile("main");
	auto context = profile->make_session(test_services(mock)).snapshot();
	auto root    = parser.make_catalog_getter("main");
	auto invalid = co_await root->latest(context, {.limit = 1});
	REQUIRE_FALSE(invalid.has_value());
	CHECK(invalid.error().code == RequestErrorCode::UnexpectedResponse);
#if ANIPARSE_JSON_DIAGNOSTICS
	CHECK(invalid.error().message.find("$.data[0].id") != std::string::npos);
#endif
	mock->response->body = R"({"data":[{"id":"38","attributes":{"canonicalTitle":42}}]})";
	auto metadata        = co_await root->latest(context, {.limit = 1});
#if ANIPARSE_JSON_STRICT
	REQUIRE_FALSE(metadata.has_value());
#if ANIPARSE_JSON_DIAGNOSTICS
	CHECK(metadata.error().message.find("$.data[0].attributes.canonicalTitle") != std::string::npos);
#endif
#else
	REQUIRE(metadata);
	REQUIRE(metadata->results.size() == 1);
	CHECK(metadata->results.front().manga->preview_info()->common.title.empty());
#endif
}

TEST_CASE("Kitsu preserves zero metadata and rejects malformed scores", "[Kitsu][optional-metadata]") {
    namespace api = aniparse::parsers::kitsu;
    auto map = [](std::string_view text) {
        return boost::json::value_to<api::dto::Resource>(boost::json::parse(text), nullptr);
    };
    const auto absent = map(R"({"id":"1","attributes":{}})");
    CHECK_FALSE(api::media_to_info(absent).total_chapters);
    CHECK_FALSE(api::anime_to_info(absent).total_episodes);
    CHECK_FALSE(api::media_to_info(absent).common.rating);
    const auto zero = map(R"({"id":"1","attributes":{"chapterCount":0,"episodeCount":0,"averageRating":"0"}})");
    CHECK(api::media_to_info(zero).total_chapters == 0);
    CHECK(api::anime_to_info(zero).total_episodes == 0);
    const auto info = api::media_to_info(zero);
    REQUIRE(info.common.rating);
    CHECK(info.common.rating->score() == 0);
    const auto invalid = map(R"({"id":"1","attributes":{"averageRating":"12oops"}})");
    CHECK_FALSE(api::media_to_info(invalid).common.rating);
}
