/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include "aniparse/media/ImageResource.hpp"

#include <optional>
#include <string_view>

namespace aniparse::parsers::detail {

/**
 * @brief Find compiled-in parser artwork without fetching or decoding it.
 * @param key Path relative to src/parsers, such as "anilist/assets/icon.png".
 * @return Encoded image views into static storage, or nullopt for an unknown key.
 */
[[nodiscard]] std::optional<EmbeddedImage> parser_artwork(std::string_view key);

} // namespace aniparse::parsers::detail
