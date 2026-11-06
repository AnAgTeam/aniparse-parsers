/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "catch_amalgamated.hpp"
#include "aniparse/parsers/demo/DemoAssets.hpp"
#include "aniparse/catalog/CatalogInfo.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace aniparse;

TEST_CASE("Embedded demo images preserve the encoded files and static storage", "[images][embedded]") {
	const std::filesystem::path root = std::filesystem::path(ANIPARSE_PARSERS_TESTS_DIR)
	    .parent_path() / "src/parsers/demo/assets";
	std::size_t count = 0;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
		if (entry.path().extension() != ".png") continue;
		const auto key = entry.path().lexically_relative(root).generic_string();
		CAPTURE(key);
		auto image = parsers::demo::asset_image(key);
		REQUIRE(image);
		CHECK(image->mime_type == "image/png");
		std::ifstream file(entry.path(), std::ios::binary);
		REQUIRE(file.good());
		const std::vector<unsigned char> expected{std::istreambuf_iterator<char>(file), {}};
		const auto expected_bytes = std::as_bytes(std::span{expected});
		CHECK(std::ranges::equal(image->bytes, expected_bytes));
		auto legacy = parsers::demo::asset_bytes(key);
		REQUIRE(legacy);
		CHECK(std::ranges::equal(std::as_bytes(*legacy), image->bytes));

		CatalogInfo metadata{.icon = *image};
		const auto copied = metadata.icon;
		const auto* address = image->bytes.data();
		image.reset();
		metadata.icon.reset();
		const auto& embedded = std::get<EmbeddedImage>(*copied);
		CHECK(embedded.bytes.data() == address);
		CHECK(std::ranges::equal(embedded.bytes, expected_bytes));
		++count;
	}
	CHECK(count > 0);
	CHECK_FALSE(parsers::demo::asset_image("missing.png"));
	CHECK_FALSE(parsers::demo::asset_bytes("missing.png"));
}

TEST_CASE("Catalog artwork retains the remote image fetch policy", "[images][embedded]") {
	Image remote{
	    .variants = {{.url = "https://example.com/icon.webp"}},
	};
	remote.headers.set("Referer", "https://example.com/");
	CatalogInfo metadata{.icon = remote};
	const auto& image = std::get<Image>(*metadata.icon);
	CHECK(image.variants.front().url == remote.variants.front().url);
	CHECK(image.headers.get("Referer") == remote.headers.get("Referer"));
	CHECK_FALSE(CatalogInfo{}.icon);
}
