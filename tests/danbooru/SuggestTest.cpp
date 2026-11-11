/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "../TestServices.hpp"
#include "LiveTest.hpp"
#include "LiveClient.hpp"

#include "CoroTest.hpp"
#include "support/ParserTest.hpp"
#include "danbooru/DanbooruChecks.hpp"

#include "aniparse/parsers/danbooru/DanbooruImagesGetter.hpp"
#include "aniparse/parsers/danbooru/DanbooruParser.hpp"

// Autocomplete tests for DanbooruImagesGetter::suggest, driven through the shared
// canned client, plus explicitly enabled network checks. Exercises
// the request building (autocomplete endpoint, artist-kind narrowing) and the
// mapping of Danbooru's tag categories onto the search-key axes.

using namespace aniparse;
using aniparse::parsers::DanbooruImagesGetter;
using aniparse::parsertest::context_over;
using aniparse::parsertest::fixture_context;
using aniparse::parsertest::make_mock;
using aniparse::parsertest::read_fixture;

namespace {

std::shared_ptr<parsertest::CannedClientMock> suggest_mock() {
	return make_mock(read_fixture("danbooru/fixtures/autocomplete_cirno.json"));
}

} // namespace

CORO_TEST_CASE("suggest maps autocomplete entries onto search-key axes", "[danbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::DanbooruParser>(mock);

	DanbooruImagesGetter getter;
	auto result = co_await getter.suggest(context, "cir", std::nullopt);
	REQUIRE(result.has_value());
	REQUIRE(result->size() == 4);

	// value + label + popularity, and the tag category mapped to a search-key axis.
	CHECK((*result)[0].value == "cirno");
	CHECK((*result)[0].label == "cirno");
	REQUIRE((*result)[0].count.has_value());
	CHECK(*(*result)[0].count == 90000);
	REQUIRE((*result)[0].category.has_value());
	CHECK(*(*result)[0].category == search_keys::character);  // category 4

	CHECK((*result)[2].value == "cirnyaa");
	CHECK(*(*result)[2].category == search_keys::artist);     // category 1
	CHECK(*(*result)[3].category == search_keys::series);     // category 3 (copyright)
}

CORO_TEST_CASE("suggest builds the autocomplete request; artist kind narrows the type", "[danbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::DanbooruParser>(mock);

	DanbooruImagesGetter getter;
	auto result = co_await getter.suggest(context, "cir", std::string(search_keys::artist));
	REQUIRE(result.has_value());

	const auto* configured = std::get_if<ConfiguredGetRequest>(&mock->request);
	REQUIRE(configured != nullptr);
	const GetRequest& req = configured->request;

	CHECK(req.url.ends_with("/autocomplete.json"));
	CHECK(req.url_params.get("search[query]") == "cir");
	CHECK(req.url_params.get("search[type]") == "artist");   // artist axis -> dedicated type
}

CORO_TEST_CASE("suggest advertises the capability in load_search_capabilities", "[danbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::DanbooruParser>(mock);

	DanbooruImagesGetter getter;
	auto support = co_await getter.load_search_capabilities(context);
	REQUIRE(support.has_value());
	CHECK(support->capabilities.has(capabilities_flags::supports_suggestions));
	REQUIRE(support->supported_suggestion_kinds.size() == 1);
	CHECK(support->supported_suggestion_kinds.front() == search_keys::artist);
}

CORO_TEST_CASE("Danbooru: suggest shape from fixture", "[Danbooru]") {
	parsers::DanbooruParser parser;
	RequestContext context = fixture_context<parsers::DanbooruParser>("danbooru/fixtures/autocomplete_cirno.json");
	co_await danbooru_checks::assert_suggest_shape(context, "cir");
}

LIVE_CORO_TEST_CASE("Danbooru: live suggest shape", "[Danbooru]") {
    parsers::DanbooruParser parser;
    auto profile = parser.make_profile("main");
    REQUIRE(profile);
    auto context = profile->make_session(test_services(aniparse::test::make_live_client())).snapshot();
    co_await danbooru_checks::assert_suggest_shape(context, "cir");
}

CORO_TEST_CASE("Danbooru suggestions preserve zero without inventing missing counts", "[Danbooru][optional-metadata]") {
    auto mock = make_mock(R"([{"value":"unknown"},{"value":"zero","post_count":0},{"value":"negative","post_count":-1}])");
    auto context = context_over<parsers::DanbooruParser>(mock);
    DanbooruImagesGetter getter;
    const auto result = co_await getter.suggest(context, "test", std::nullopt);
    REQUIRE(result);
    REQUIRE(result->size() == 3);
    CHECK_FALSE((*result)[0].count);
    CHECK((*result)[1].count == 0);
    CHECK_FALSE((*result)[2].count);
}
