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
#include "gelbooru/GelbooruChecks.hpp"

#include "aniparse/parsers/gelbooru/GelbooruImagesGetter.hpp"
#include "aniparse/parsers/gelbooru/GelbooruParser.hpp"

// Autocomplete tests for GelbooruImagesGetter::suggest over the credential-free
// autocomplete2 endpoint. Exercises the string post_count parsing and category
// mapping. The live variant works without an api_key (unlike search).

using namespace aniparse;
using aniparse::parsers::GelbooruImagesGetter;
using aniparse::parsertest::context_over;
using aniparse::parsertest::fixture_context;
using aniparse::parsertest::make_mock;
using aniparse::parsertest::read_fixture;

namespace {

std::shared_ptr<parsertest::CannedClientMock> suggest_mock() {
	return make_mock(read_fixture("gelbooru/fixtures/autocomplete_cat.json"));
}

} // namespace

CORO_TEST_CASE("gelbooru suggest maps autocomplete2 rows onto search-key axes", "[gelbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::GelbooruParser>(mock);

	GelbooruImagesGetter getter;
	auto result = co_await getter.suggest(context, "cat", std::nullopt);
	REQUIRE(result.has_value());
	REQUIRE(result->size() == 3);

	CHECK((*result)[0].value == "cat_ears");
	CHECK((*result)[0].label == "cat_ears");
	REQUIRE((*result)[0].count.has_value());
	CHECK(*(*result)[0].count == 418575);       // post_count arrives as a STRING
	CHECK_FALSE((*result)[0].category.has_value()); // "tag" -> untyped

	CHECK(*(*result)[1].category == search_keys::character);
	CHECK(*(*result)[2].category == search_keys::artist);
}

CORO_TEST_CASE("gelbooru suggest builds the autocomplete2 request", "[gelbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::GelbooruParser>(mock);

	GelbooruImagesGetter getter;
	auto result = co_await getter.suggest(context, "cat", std::nullopt);
	REQUIRE(result.has_value());

	const auto* configured = std::get_if<ConfiguredGetRequest>(&mock->request);
	REQUIRE(configured != nullptr);
	const GetRequest& req = configured->request;
	CHECK(req.url == "https://gelbooru.com/index.php");
	CHECK(req.url_params.get("page") == "autocomplete2");
	CHECK(req.url_params.get("term") == "cat");
	CHECK(req.url_params.get("type") == "tag_query");
}

CORO_TEST_CASE("gelbooru advertises suggestions in load_search_capabilities", "[gelbooru]") {
	auto mock = suggest_mock();
	RequestContext context = context_over<parsers::GelbooruParser>(mock);

	GelbooruImagesGetter getter;
	auto support = co_await getter.load_search_capabilities(context);
	REQUIRE(support.has_value());
	CHECK(support->capabilities.has(capabilities_flags::supports_suggestions));
}

CORO_TEST_CASE("Gelbooru: suggest shape from fixture", "[Gelbooru]") {
	parsers::GelbooruParser parser;
	RequestContext context = fixture_context<parsers::GelbooruParser>("gelbooru/fixtures/autocomplete_cat.json");
	co_await gelbooru_checks::assert_suggest_shape(context, "cat");
}

LIVE_CORO_TEST_CASE("Gelbooru: live suggest shape", "[Gelbooru]") {
    parsers::GelbooruParser parser;
    auto profile = parser.make_profile("main");
    REQUIRE(profile);
    auto context = profile->make_session(test_services(aniparse::test::make_live_client())).snapshot();
    co_await gelbooru_checks::assert_suggest_shape(context, "cat");
}

CORO_TEST_CASE("Gelbooru suggestions distinguish zero from invalid numeric text", "[Gelbooru][optional-metadata]") {
    auto mock = make_mock(R"([{"value":"unknown"},{"value":"zero","post_count":"0"},{"value":"invalid","post_count":"12oops"},{"value":"overflow","post_count":"99999999999999999999999999999999"}])");
    auto context = context_over<parsers::GelbooruParser>(mock);
    GelbooruImagesGetter getter;
    const auto result = co_await getter.suggest(context, "test", std::nullopt);
    REQUIRE(result);
    REQUIRE(result->size() == 4);
    CHECK_FALSE((*result)[0].count);
    CHECK((*result)[1].count == 0);
    CHECK_FALSE((*result)[2].count);
    CHECK_FALSE((*result)[3].count);
}
