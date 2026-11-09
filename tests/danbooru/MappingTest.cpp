/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "support/ParserTest.hpp"

#include "aniparse/parsers/danbooru/detail/DanbooruApi.hpp"

#include <aniparse/json/Decode.hpp>
#include <aniparse/parsers/danbooru/DanbooruEngine.hpp>
#include <boost/json.hpp>

// Deterministic mapping tests over synthetic, schema-faithful Danbooru fixtures
// (see danbooru/fixtures/*.json). These drive only the pure mapping surface of
// DanbooruApi.hpp — no network, no live host — so they gate the exact layer that
// carried the dangling tag-undercount bug and run clean under AddressSanitizer.

namespace danbooru = aniparse::parsers::danbooru;
using aniparse::ImageItemKind;
using aniparse::parsertest::load_fixture_json;

namespace {

boost::json::value load_post(std::string_view name) {
	return load_fixture_json(std::string("danbooru/fixtures/") + std::string(name));
}

} // namespace

namespace {
danbooru::dto::Post read_post(const boost::json::value& value) {
	// Mapping tests exercise production tolerance explicitly in either build.
	auto model = aniparse::json::decode<danbooru::dto::Post>(value, nullptr);
	REQUIRE(model);
	return std::move(*model);
}
} // namespace

TEST_CASE("still post maps every tag category in append order", "[danbooru]") {
	boost::json::value doc = load_post("post_still.json");
	aniparse::ImageContainerInfo info = danbooru::post_to_container_info(read_post(doc));

	// 1 artist + 1 copyright + 1 character + 40 general + 2 meta = 45. The old
	// dangling bug truncated this to ~5, so the exact count is the regression guard.
	REQUIRE(info.common.tags.size() == 45);

	// Append order is artist, copyright, character, general, meta.
	CHECK(info.common.tags.front().name == "example_artist");
	CHECK(info.common.tags[1].name == "touhou_project");
	CHECK(info.common.tags[2].name == "cirno");
	// A general tag deep in the list — present only if the whole string was walked,
	// not just its first few tokens (the discriminating check vs the truncation bug).
	CHECK(info.common.tags[42].name == "z_final_general_tag");
	CHECK(info.common.tags[43].name == "highres");
	CHECK(info.common.tags.back().name == "absurdres");

	// ref round-trips the raw token (the token-as-key invariant).
	CHECK(info.common.tags[2].ref == "cirno");
}

TEST_CASE("still post synthesizes title and maps container metadata", "[danbooru]") {
	boost::json::value doc = load_post("post_still.json");
	aniparse::ImageContainerInfo info = danbooru::post_to_container_info(read_post(doc));

	CHECK(info.id == 5000001);
	CHECK(info.common.title == "cirno (touhou_project)");
	REQUIRE(info.common.series.size() == 1);
	CHECK(info.common.series.front().name == "touhou_project");
	CHECK(info.common.revision == "2026-01-02T03:04:05.678-05:00");
	REQUIRE(info.total_items.has_value());
	CHECK(*info.total_items == 1);
	REQUIRE(info.common.previews.size() == 1);
	CHECK(info.common.is_hentai == false);
	CHECK(info.common.age_restriction == 0);
}

TEST_CASE("still post maps its single media leaf", "[danbooru]") {
	boost::json::value doc = load_post("post_still.json");
	std::optional<aniparse::ImageItem> item = danbooru::post_to_item(read_post(doc));

	REQUIRE(item.has_value());
	CHECK(item->kind == ImageItemKind::Still);
	CHECK(item->image.variants.front().url == "https://cdn.example-booru.test/data/still_5000001.png");
	REQUIRE(item->image.variants.front().size.has_value());
	CHECK(item->image.variants.front().size->width == 1200);
	CHECK(item->image.variants.front().size->height == 1600);
	// A still needs no poster and cdn.donmai.us serves a bare GET (no Referer).
	CHECK_FALSE(item->poster.has_value());
	CHECK(item->image.headers.empty());
}

TEST_CASE("webm post is Video with a poster", "[danbooru]") {
	boost::json::value doc = load_post("post_video.json");
	std::optional<aniparse::ImageItem> item = danbooru::post_to_item(read_post(doc));

	REQUIRE(item.has_value());
	CHECK(item->kind == ImageItemKind::Video);
	REQUIRE(item->poster.has_value());
	CHECK(item->poster->variants.front().url == "https://cdn.example-booru.test/data/preview/clip_5000002.jpg");
}

TEST_CASE("ugoira swaps the zip for a playable sample variant", "[danbooru]") {
	boost::json::value doc = load_post("post_ugoira.json");
	std::optional<aniparse::ImageItem> item = danbooru::post_to_item(read_post(doc));

	REQUIRE(item.has_value());
	// zip alone derives to Animated; the sample-variant swap upgrades it to Video.
	CHECK(item->kind == ImageItemKind::Video);
	CHECK(item->image.variants.front().url == "https://cdn.example-booru.test/data/sample/ugoira_5000003.webm");
}

TEST_CASE("banned post yields metadata but no media leaf", "[danbooru]") {
	boost::json::value doc = load_post("post_banned.json");

	// A null file_url means no servable file -> no media item.
	CHECK_FALSE(danbooru::post_to_item(read_post(doc)).has_value());

	// The surviving metadata still maps (container-of-one keeps its info).
	aniparse::ImageContainerInfo info = danbooru::post_to_container_info(read_post(doc));
	CHECK(info.id == 5000004);
	CHECK(info.common.title == "cirno (original)");
	CHECK_FALSE(info.common.tags.empty());
}

TEST_CASE("derive_kind maps file extensions to media kinds", "[danbooru]") {
	CHECK(danbooru::derive_kind("webm") == ImageItemKind::Video);
	CHECK(danbooru::derive_kind("mp4") == ImageItemKind::Video);
	CHECK(danbooru::derive_kind("gif") == ImageItemKind::Animated);
	CHECK(danbooru::derive_kind("zip") == ImageItemKind::Animated);
	CHECK(danbooru::derive_kind("png") == ImageItemKind::Still);
	CHECK(danbooru::derive_kind("jpg") == ImageItemKind::Still);
	CHECK(danbooru::derive_kind("webp") == ImageItemKind::Still);
}

TEST_CASE("rating drives the hentai marker and age restriction", "[danbooru]") {
	// A one-field object — exercises the rating branch with no media, no content.
	auto info_for = [](const char* rating) {
		boost::json::object post;
		post["id"]     = 1;
		post["rating"] = rating;
		return danbooru::post_to_container_info(read_post(post));
	};
	CHECK(info_for("g").common.is_hentai == false);
	CHECK(info_for("g").common.age_restriction == 0);
	CHECK(info_for("s").common.age_restriction == 0);
	CHECK(info_for("q").common.age_restriction == 18);
	CHECK(info_for("q").common.is_hentai == false);
	CHECK(info_for("e").common.is_hentai == true);
	CHECK(info_for("e").common.age_restriction == 18);
}

TEST_CASE("extract_post_id reads the digits after /posts/", "[danbooru]") {
	CHECK(danbooru::extract_post_id("/posts/12345") == 12345);
	CHECK(danbooru::extract_post_id("/posts/12345/some-slug") == 12345);
	CHECK(danbooru::extract_post_id("https://danbooru.donmai.us/posts/678?q=x") == 678);
	CHECK_FALSE(danbooru::extract_post_id("/artists/9").has_value());
	CHECK_FALSE(danbooru::extract_post_id("/posts/").has_value());
	CHECK_FALSE(danbooru::extract_post_id("/posts/abc").has_value());
}

TEST_CASE("variant selection preserves first-match and malformed-entry behavior", "[danbooru][json-models]") {
	auto post = boost::json::parse(R"({"id":1,"file_ext":"zip","file_url":"original.zip","media_asset":{"variants":[null,7,{"type":"original","url":"wrong"},{"type":"sample","url":"first.webm"},{"type":"sample","url":"second.webm"}]}})");
	auto item = danbooru::post_to_item(read_post(post));
	REQUIRE(item);
	CHECK(item->image.variants.front().url == "first.webm");
    CHECK(item->kind == ImageItemKind::Video);

    // A first matching entry with no usable URL must not fall through to a later one.
    auto& variants = post.as_object().at("media_asset").as_object().at("variants").as_array();
    variants[3].as_object()["url"] = nullptr;
	item                           = danbooru::post_to_item(read_post(post));
	REQUIRE(item);
	CHECK(item->image.variants.front().url == "original.zip");
    CHECK(item->kind == ImageItemKind::Animated);

    for (auto malformed : {"null", "{}", "[]", R"({"variants":42})"}) {
        post.as_object()["media_asset"] = boost::json::parse(malformed);
		item                            = danbooru::post_to_item(read_post(post));
		REQUIRE(item);
		CHECK(item->image.variants.front().url == "original.zip");
    }
}
