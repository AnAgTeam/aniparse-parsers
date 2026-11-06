/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/demo/DemoAssets.hpp"

namespace aniparse::parsers::demo {

std::optional<std::span<const unsigned char>> asset_bytes(std::string_view key) {
	if (auto image = asset_image(key)) {
		return std::span{reinterpret_cast<const unsigned char*>(image->bytes.data()),
		                 image->bytes.size()};
	}
	return std::nullopt;
}

} // namespace aniparse::parsers::demo
