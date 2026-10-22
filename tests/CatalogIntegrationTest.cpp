/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "CoroTest.hpp"
#include "support/ParserTest.hpp"
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/source/ParserStore.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/demo/DemoParser.hpp"

using namespace aniparse;

CORO_TEST_CASE("Kitsu native catalog preserves preview pagination and stored identity", "[content-catalog]") {
    parsers::KitsuParser parser;
    auto mock = parsertest::make_mock(R"({
        "data": [{"type":"manga","id":"38","attributes":{
            "canonicalTitle":"Fixture title","posterImage":{"original":"https://example.org/card.jpg"}
        }}],"meta":{"count":17}
    })");
    auto context = parsertest::context_over(mock);
    context = context.new_with_config(parser.profile("main")->make_config());
    auto root = parser.catalog_getter("main");
    REQUIRE(root);
    auto found = co_await root->search(context, {.query = "Fixture"}, {.from = 4, .limit = 1});
    REQUIRE(found);
    REQUIRE(found->results.size() == 1);
    CHECK(found->results.front().offset == 4);
    CHECK(found->next_offset == 5);
    CHECK(found->total_count == 17);
    auto& entry = found->results.front().item;
    REQUIRE(entry.manga);
    CHECK_FALSE(entry.anime);
    auto preview = entry.preview_info();
    REQUIRE(preview);
    CHECK(preview->title == "Fixture title");
    REQUIRE(preview->previews.size() == 1);
    CHECK(preview->previews.front().url == "https://example.org/card.jpg");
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
    CHECK_FALSE(parser.catalog_getter("unknown"));
    CHECK(std::holds_alternative<std::monostate>(mock->request));
    auto latest = co_await root->latest(context, {.from = 4, .limit = 1});
    REQUIRE(latest);
    CHECK(latest->results.size() == 1);
}

TEST_CASE("Public manga sources expose the same catalog contract", "[content-catalog]") {
    parsers::KitsuParser kitsu;
    parsers::AniListParser anilist;
    std::vector<Parser*> sources{&kitsu, &anilist};
#ifdef ANIPARSE_TEST_WITH_DEMO
    parsers::demo::DemoParser demo;
    sources.push_back(&demo);
#endif
    for (Parser* parser : sources) {
        const auto scopes = parser->scopes();
        REQUIRE(scopes.size() == 1);
        auto root = parser->catalog_getter(scopes.front().id);
        REQUIRE(root);
        CHECK(root->scope().id == scopes.front().id);
        CHECK(root->scope().kinds.has(catalog_kinds::manga));
        CHECK_FALSE(root->scope().kinds.has(catalog_kinds::anime));
        CHECK(root->scope().capabilities.reading == scopes.front().capabilities.reading);
    }
}

TEST_CASE("Metadata source URL routing supplies a declared catalog ID", "[content-catalog]") {
    ParserStore store;
    auto parser = std::make_shared<parsers::KitsuParser>();
    store.add_parser(parser);
    auto route = store.route_url("https://kitsu.io/manga/38");
    REQUIRE(route);
    REQUIRE(route->scope_id);
    CHECK(*route->scope_id == "main");
    CHECK(route->type == GetterSuggestionType::Manga);
    auto root = route->parser->catalog_getter(*route->scope_id);
    REQUIRE(root);
    CHECK(root->scope().kinds.has(catalog_kinds::manga));
    CHECK_FALSE(store.route_url("https://kitsu.io/anime/38"));
}
