/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "TestServices.hpp"
#include "CoroTest.hpp"
#include "LiveTest.hpp"
#include "LiveClient.hpp"
#include "support/ParserTest.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/source/ParserStore.hpp"

using namespace aniparse;
namespace {
constexpr auto mixed_page = R"({"data":{"GenreCollection":["Action"],"Page":{
    "media":[
        {"id":1,"type":"ANIME","title":{"english":"Anime card"}},
        {"id":2,"type":"MANGA","title":{"english":"Manga card"}}
    ],"pageInfo":{"total":2}
}}})";
boost::json::value post_body(const parsertest::CannedClientMock& mock) {
    return boost::json::parse(std::get<ConfiguredPostRequest>(mock.request).request.body);
}
}

TEST_CASE("Public catalogs provide embedded PNG icons", "[metadata][artwork]") {
    parsers::AniListParser anilist;
    parsers::KitsuParser kitsu;
    for (const Parser* parser : std::vector<const Parser*>{&anilist, &kitsu}) {
        for (const auto& catalog : parser->catalogs()) {
            CAPTURE(parser->identifier(), catalog.id);
            REQUIRE(catalog.icon);
            REQUIRE(std::holds_alternative<EmbeddedImage>(*catalog.icon));
            const auto& icon = std::get<EmbeddedImage>(*catalog.icon);
            CHECK(icon.mime_type == "image/png");
            CHECK_FALSE(icon.bytes.empty());
            const auto root = parser->make_catalog_getter(catalog.id);
            REQUIRE(root->info().icon);
            CHECK(std::get<EmbeddedImage>(*root->info().icon).bytes.data() == icon.bytes.data());
        }
    }
}

CORO_TEST_CASE("AniList mixed search and latest retain each media kind", "[AniList][metadata]") {
    parsers::AniListParser parser;
    auto mock = parsertest::make_mock(mixed_page);
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("main");
    auto support = co_await root->load_search_capabilities(context);
    REQUIRE(support);
    const auto& type = std::get<SelectionCapabilities>(support->supported_filters.at("media_type").capabilities);
    CHECK_FALSE(type.multiple);
    CHECK(type.options.contains("ANIME"));
    CHECK(type.options.contains("MANGA"));
    auto page = co_await root->search(context, {}, {});
    REQUIRE(page);
    REQUIRE(page->results.size() == 2);
    CHECK(page->results[0].item.anime);
    CHECK_FALSE(page->results[0].item.manga);
    CHECK(page->results[1].item.manga);
    CHECK_FALSE(page->results[1].item.anime);
    CHECK(page->results[0].item.preview_info()->title == "Anime card");
    CHECK_FALSE(post_body(*mock).at("variables").as_object().contains("type"));
    for (const std::string token : {"ANIME", "MANGA"}) {
        SearchRequestQuery query{.filters = {{"media_type", SelectionValue{.included = {token}}}}};
        auto filtered = co_await root->search(context, query, {});
        REQUIRE(filtered);
        CHECK(post_body(*mock).at("variables").at("type").as_string() == token);
    }
    auto invalid = co_await root->search(context,
        {.filters = {{"media_type", SelectionValue{.included = {"ANIME", "MANGA"}}}}}, {});
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error().code == RequestErrorCode::InvalidArguments);
    auto latest = co_await root->latest(context, {.from = 1, .limit = 1});
    REQUIRE(latest);
    REQUIRE(latest->results.size() == 1);
    CHECK(latest->results[0].item.manga);
    CHECK(latest->results[0].offset == 1);
}

CORO_TEST_CASE("Metadata URLs and durable identities reopen both formats", "[AniList][Kitsu][metadata]") {
    ParserStore store;
    store.add_parser(std::make_shared<parsers::AniListParser>());
    store.add_parser(std::make_shared<parsers::KitsuParser>());
    for (const std::string host : {"anilist.co", "kitsu.app"}) {
        auto mock = parsertest::make_mock("{}");
        for (const auto kind : {MediaKind::Anime, MediaKind::Manga}) {
            const std::string domain = kind == MediaKind::Anime ? "anime" : "manga";
            auto route = store.route_url("https://" + host + "/" + domain + "/38/title");
            REQUIRE(route);
            REQUIRE(route->catalog_id);
            CHECK(*route->catalog_id == (host == "kitsu.app" && kind == MediaKind::Anime ? "anime" : "main"));
            auto root = route->parser->make_catalog_getter(*route->catalog_id);
            auto profile = route->parser->make_profile(root->info().profile_id);
            auto context = profile->make_session(test_services(mock)).snapshot();
            auto entry = co_await root->parse_url(context, route->url);
            REQUIRE(entry);
            REQUIRE(entry->has(kind));
            auto data = kind == MediaKind::Anime ? co_await entry->anime->serialize() : co_await entry->manga->serialize();
            REQUIRE(data);
            CHECK(data->url == "38");
            CHECK(data->params.empty());
            auto restored = co_await root->from_serialized(*data, kind);
            REQUIRE(restored);
            REQUIRE(restored->has(kind));
            const auto canonical = kind == MediaKind::Anime ? restored->anime->canonical_url(context) : restored->manga->canonical_url(context);
            CHECK(canonical == "https://" + host + "/" + domain + "/38");
            data->params["format_version"] = "999";
            auto unknown = co_await root->from_serialized(*data, kind);
            REQUIRE_FALSE(unknown);
            CHECK(unknown.error().code == RequestErrorCode::InvalidArguments);
        }
        CHECK(std::holds_alternative<std::monostate>(mock->request));
    }
}

CORO_TEST_CASE("AniList anime detail and cross-media relations preserve identity and offsets", "[AniList][metadata]") {
    parsers::AniListParser parser;
    auto mock = parsertest::make_mock(R"({"data":{"Media":{
        "id":38,"idMal":99,"title":{"english":"Full anime"},"episodes":12,"duration":24,
        "season":"SPRING","seasonYear":2020,"status":"FINISHED",
        "startDate":{"year":2020,"month":4,"day":5},
        "description":"<p>Synopsis</p>","relations":{"edges":[
            {"relationType":"ADAPTATION","node":{"id":40,"type":"MANGA","title":{"english":"Source manga"}}},
            {"relationType":"SEQUEL","node":{"id":41,"type":"ANIME","title":{"english":"Next season"}}}
        ]}
    }}})");
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("main");
    auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Anime);
    REQUIRE(entry);
    auto info = co_await entry->anime->load_info(context);
    REQUIRE(info);
    CHECK(info->id == "38");
    CHECK(info->total_episodes == 12);
    REQUIRE(info->common.release_time);
    CHECK(info->common.release_time->precision == DatePrecision::Day);
    CHECK(info->common.release_time->time == std::chrono::sys_days{std::chrono::year(2020)/4/5});
    CHECK(info->episode_duration == std::chrono::minutes(24));
    REQUIRE(info->common.external_ids.size() == 1);
    CHECK(info->common.external_ids.front().kind == MediaKind::Anime);
    CHECK(post_body(*mock).at("variables").at("type").as_string() == "ANIME");
    auto related = co_await entry->anime->load_related(context, {.from = 1, .limit = 1});
    REQUIRE(related);
    REQUIRE(related->results.size() == 1);
    CHECK(related->total_count == 2);
    CHECK(related->next_offset == 2);
    CHECK(related->results[0].offset == 1);
    CHECK(related->results[0].item.relation == "sequel");
    auto all = co_await entry->anime->load_related(context, {});
    REQUIRE(all);
    for (const auto& row : all->results) {
        REQUIRE(row.item.handle);
        auto reopened = co_await root->from_serialized(*row.item.handle, row.item.kind);
        REQUIRE(reopened);
        CHECK(reopened->has(row.item.kind));
    }
    auto manga = co_await root->from_serialized({.url = "40"}, MediaKind::Manga);
    REQUIRE(manga);
    auto reverse = co_await manga->manga->load_related(context, {});
    REQUIRE(reverse);
    CHECK(post_body(*mock).at("variables").at("type").as_string() == "MANGA");
    auto video = co_await entry->anime->load_episode_sources(context, {}, {});
    REQUIRE_FALSE(video);
    CHECK(video.error().code == RequestErrorCode::NotImplemented);
}

CORO_TEST_CASE("Kitsu anime catalog selects anime endpoints and foreign identity namespaces", "[Kitsu][metadata]") {
    parsers::KitsuParser parser;
    REQUIRE(parser.catalogs().size() == 2);
    CHECK(parser.catalogs()[0].profile_id == parser.catalogs()[1].profile_id);
    auto mock = parsertest::make_mock(R"({"data":[{"type":"anime","id":"38","attributes":{"canonicalTitle":"Anime"}}],
        "included":[{"type":"anime","id":"38","attributes":{"canonicalTitle":"Mapped anime"}},
                    {"type":"manga","id":"38","attributes":{"canonicalTitle":"Different manga"}}],"meta":{"count":9}})");
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("anime");
    auto page = co_await root->search(context, {.query = "Anime"}, {.from = 2, .limit = 1});
    REQUIRE(page);
    REQUIRE(page->results.size() == 1);
    CHECK(page->results[0].item.anime);
    CHECK(page->results[0].item.preview_info()->title == "Anime");
    auto request = std::get<ConfiguredGetRequest>(mock->request).request;
    CHECK(request.url.ends_with("/anime"));
    CHECK(request.url_params.get("page[offset]") == "2");
    for (const std::string key : {"mal_id", "anilist_id"}) {
        auto mapped = co_await root->search(context,
            {.filters = {{key, SelectionValue{.included = {"123"}}}}}, {});
        REQUIRE(mapped);
        REQUIRE(mapped->results.size() == 1);
        REQUIRE(mapped->results[0].item.anime);
        CHECK(mapped->results[0].item.preview_info()->title == "Mapped anime");
        request = std::get<ConfiguredGetRequest>(mock->request).request;
        CHECK(request.url.ends_with("/mappings"));
        CHECK(request.url_params.get("filter[externalSite]") == (key == "mal_id" ? "myanimelist/anime" : "anilist/anime"));
    }
    auto latest = co_await root->latest(context, {});
    REQUIRE(latest);
    CHECK(std::get<ConfiguredGetRequest>(mock->request).request.url.ends_with("/anime"));
}

CORO_TEST_CASE("Kitsu related handles cross catalogs without conflating equal IDs", "[Kitsu][metadata]") {
    parsers::KitsuParser parser;
    auto mock = parsertest::make_mock(R"({"data":[
        {"type":"mediaRelationships","id":"1","attributes":{"role":"adaptation"},
         "relationships":{"destination":{"data":{"type":"manga","id":"38"}}}},
        {"type":"mediaRelationships","id":"2","attributes":{"role":"sequel"},
         "relationships":{"destination":{"data":{"type":"anime","id":"38"}}}}
    ],"included":[
        {"type":"anime","id":"38","attributes":{"canonicalTitle":"Anime"}},
        {"type":"manga","id":"38","attributes":{"canonicalTitle":"Manga"}}
    ],"meta":{"count":7}})");
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    for (const auto kind : {MediaKind::Anime, MediaKind::Manga}) {
        auto root = parser.make_catalog_getter(kind == MediaKind::Anime ? "anime" : "main");
        auto entry = co_await root->from_serialized({.url = "38"}, kind);
        REQUIRE(entry);
        auto related = kind == MediaKind::Anime ? co_await entry->anime->load_related(context, {.from = 3, .limit = 2})
                                               : co_await entry->manga->load_related(context, {.from = 3, .limit = 2});
        REQUIRE(related);
        REQUIRE(related->results.size() == 2);
        CHECK(related->next_offset == 5);
        CHECK(related->total_count == 7);
        CHECK(related->results[0].item.title == "Manga");
        CHECK(related->results[1].item.title == "Anime");
        CHECK(related->results[0].item.kind == MediaKind::Manga);
        CHECK(related->results[1].item.kind == MediaKind::Anime);
        const auto& request = std::get<ConfiguredGetRequest>(mock->request).request;
        CHECK(request.url.ends_with(kind == MediaKind::Anime ? "/anime/38/media-relationships" : "/manga/38/media-relationships"));
        CHECK(request.url_params.get("page[offset]") == "3");
        for (const auto& row : related->results) {
            REQUIRE(row.item.handle);
            auto reopened = co_await root->from_serialized(*row.item.handle, row.item.kind);
            REQUIRE(reopened);
            CHECK(reopened->has(row.item.kind));
        }
    }
}

CORO_TEST_CASE("Kitsu anime slug detail retains anime external IDs and metadata", "[Kitsu][metadata]") {
    parsers::KitsuParser parser;
    auto mock = parsertest::make_mock(R"({"data":[{"type":"anime","id":"38","attributes":{
        "canonicalTitle":"Full anime","startDate":"1998-04-03","episodeCount":24,"episodeLength":23,"status":"finished"
    }}],"included":[{"type":"mappings","id":"1","attributes":{"externalSite":"myanimelist/anime","externalId":"99"}}]})");
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("anime");
    auto entry = co_await root->from_serialized({.url = "a-slug"}, MediaKind::Anime);
    REQUIRE(entry);
    auto info = co_await entry->anime->load_info(context);
    REQUIRE(info);
    CHECK(info->id == "38");
    CHECK(info->total_episodes == 24);
    REQUIRE(info->common.release_time);
    CHECK(info->common.release_time->precision == DatePrecision::Day);
    CHECK(info->episode_duration == std::chrono::minutes(23));
    REQUIRE(info->common.external_ids.size() == 1);
    CHECK(info->common.external_ids[0].kind == MediaKind::Anime);
    const auto& request = std::get<ConfiguredGetRequest>(mock->request).request;
    CHECK(request.url.ends_with("/anime"));
    CHECK(request.url_params.get("filter[slug]") == "a-slug");
}

LIVE_CORO_TEST_CASE("AniList live anime and manga relations reopen locally", "[AniList][metadata]") {
    parsers::AniListParser parser;
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(test::make_live_client())).snapshot();
    auto root = parser.make_catalog_getter("main");
    // Fullmetal Alchemist: Brotherhood, an anime with a manga adaptation relation.
    auto entry = co_await root->from_serialized({.url = "5114"}, MediaKind::Anime);
    REQUIRE(entry);
    auto info = co_await entry->anime->load_info(context);
    if (!info) INFO(info.error().message);
    REQUIRE(info);
    CHECK_FALSE(info->common.title.empty());
    auto related = co_await entry->anime->load_related(context, {});
    if (!related) INFO(related.error().message);
    REQUIRE(related);
    bool manga_found = false;
    for (const auto& row : related->results) {
        if (row.item.kind != MediaKind::Manga) continue;
        REQUIRE(row.item.handle);
        auto manga = co_await root->from_serialized(*row.item.handle, row.item.kind);
        REQUIRE(manga);
        auto manga_info = co_await manga->manga->load_info(context);
        REQUIRE(manga_info);
        manga_found = true;
        break;
    }
    CHECK(manga_found);
    auto search = co_await root->search(context, {.query = "Fullmetal Alchemist"}, {.limit = 10});
    REQUIRE(search);
    bool has_anime = false, has_manga = false;
    for (const auto& row : search->results) {
        has_anime |= bool(row.item.anime);
        has_manga |= bool(row.item.manga);
    }
    CHECK(has_anime);
    CHECK(has_manga);
    for (const std::string token : {"ANIME", "MANGA"}) {
        auto filtered = co_await root->search(context,
            {.query = "Fullmetal Alchemist", .filters = {{"media_type", SelectionValue{.included = {token}}}}}, {.limit = 3});
        REQUIRE(filtered);
        REQUIRE_FALSE(filtered->results.empty());
        for (const auto& row : filtered->results)
            CHECK(row.item.has(token == "ANIME" ? MediaKind::Anime : MediaKind::Manga));
    }
}

LIVE_CORO_TEST_CASE("Kitsu live anime relations open source manga", "[Kitsu][metadata]") {
    parsers::KitsuParser parser;
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(test::make_live_client())).snapshot();
    auto root = parser.make_catalog_getter("anime");
    // Cowboy Bebop, a stable public anime resource with manga relations.
    auto entry = co_await root->from_serialized({.url = "1"}, MediaKind::Anime);
    REQUIRE(entry);
    auto info = co_await entry->anime->load_info(context);
    if (!info) INFO(info.error().message);
    REQUIRE(info);
    CHECK_FALSE(info->common.title.empty());
    auto related = co_await entry->anime->load_related(context, {});
    if (!related) INFO(related.error().message);
    REQUIRE(related);
    bool manga_found = false;
    for (const auto& row : related->results) {
        if (row.item.kind != MediaKind::Manga) continue;
        REQUIRE(row.item.handle);
        auto manga_root = parser.make_catalog_getter("main");
        auto manga = co_await manga_root->from_serialized(*row.item.handle, row.item.kind);
        REQUIRE(manga);
        auto manga_info = co_await manga->manga->load_info(context);
        REQUIRE(manga_info);
        manga_found = true;
        break;
    }
    CHECK(manga_found);
}

CORO_TEST_CASE("Metadata getters reject malformed responses and propagate request failures", "[AniList][Kitsu][metadata]") {
    parsers::AniListParser anilist;
    parsers::KitsuParser kitsu;
    for (Parser* parser : std::vector<Parser*>{&anilist, &kitsu}) {
        auto root = parser->make_catalog_getter("main");
        auto mock = parsertest::make_mock("{}");
        auto profile = parser->make_profile("main");
        auto context = profile->make_session(test_services(mock)).snapshot();
        auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Anime);
        REQUIRE(entry);
        auto malformed = co_await entry->anime->load_info(context);
        REQUIRE_FALSE(malformed);
        auto relations = co_await entry->anime->load_related(context, {});
        REQUIRE_FALSE(relations);
        mock->response = make_request_error(RequestErrorCode::Cancelled, "cancelled");
        auto cancelled = co_await entry->anime->load_related(context, {});
        REQUIRE_FALSE(cancelled);
        CHECK(cancelled.error().code == RequestErrorCode::Cancelled);
        mock->request = std::monostate{};
        auto negative = co_await root->search(context, {}, {.from = -1});
        REQUIRE_FALSE(negative);
        CHECK(negative.error().code == RequestErrorCode::InvalidArguments);
        CHECK(std::holds_alternative<std::monostate>(mock->request));
    }
}

CORO_TEST_CASE("Kitsu legacy slug relations resolve the stable media ID before paging", "[Kitsu][metadata]") {
    parsers::KitsuParser parser;
    auto mock = std::make_shared<parsertest::RoutedClientMock>(std::vector<std::pair<std::string, std::string>>{
        {"/anime/38/media-relationships", R"({"data":[],"meta":{"count":0}})"},
        {"/anime", R"({"data":[{"type":"anime","id":"38","attributes":{"canonicalTitle":"Resolved"}}]})"},
    });
    auto profile = parser.make_profile("main");
    auto context = profile->make_session(test_services(mock)).snapshot();
    auto root = parser.make_catalog_getter("anime");
    auto entry = co_await root->from_serialized({.url = "legacy-slug"}, MediaKind::Anime);
    REQUIRE(entry);
    auto related = co_await entry->anime->load_related(context, {});
    REQUIRE(related);
    CHECK(related->results.empty());
    CHECK(mock->requests == 2);
    CHECK(mock->urls.back().ends_with("/anime/38/media-relationships"));
}

CORO_TEST_CASE("Metadata requests leave User-Agent selection to the consumer", "[metadata][user-agent]") {
    parsers::AniListParser anilist;
    parsers::KitsuParser kitsu;
    for (Parser* parser : std::vector<Parser*>{&anilist, &kitsu}) {
        auto profile = parser->make_profile("main");
        auto root = parser->make_catalog_getter("main");
        auto entry = co_await root->from_serialized({.url = "38"}, MediaKind::Anime);
        REQUIRE(entry);
        for (const std::string user_agent : {"", "ConsumerApp/1.0", "Mozilla/5.0 (consumer-selected browser)"}) {
            CAPTURE(parser->identifier(), user_agent);
            auto mock = parsertest::make_mock("{}");
            HttpClientConfig config;
            if (!user_agent.empty()) config.request_defaults.headers.set("user-agent", user_agent);
            mock->set_config(config);
            auto context = profile->make_session(test_services(mock)).snapshot();
            // The deliberately incomplete response is irrelevant: inspect the actual request.
            (void)co_await entry->anime->load_info(context);
            REQUIRE_FALSE(std::holds_alternative<std::monostate>(mock->request));
            std::visit([&](const auto& sent) {
                if constexpr (requires { sent.request.headers; }) {
                    CHECK(sent.request.headers.get("User-Agent") == user_agent);
                    CHECK(sent.request.headers.contains("User-Agent") == !user_agent.empty());
                }
            }, mock->request);
        }
    }
}
