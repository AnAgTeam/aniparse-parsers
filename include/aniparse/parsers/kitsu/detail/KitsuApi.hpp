/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/manga/MangaGetter.hpp"
#include "aniparse/anime/AnimeInfo.hpp"

#include "aniparse/parsers/kitsu/detail/KitsuModels.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aniparse::parsers::kitsu {

/// Kitsu's public JSON:API host(s), in fallback order. The brand migrated
/// kitsu.io -> kitsu.app (media already on media.kitsu.app), so the API host is
/// declared as the parser's mirror set (@see ParserProfile::mirrors) and consumed
/// through RequestContext::base_url — a live catalog override can switch hosts
/// without a new binary. Both edges serve the same data today.
std::span<const std::string_view> api_hosts();

/// JSON:API media type — used as both Accept and Content-Type.
inline constexpr std::string_view media_type = "application/vnd.api+json";

/// The numeric ID or slug in a Kitsu anime or manga URL path, if present.
std::optional<std::string> extract_ref(std::string_view path);

/// Map a Kitsu manga resource (id + attributes) to a preview MangaInfo
/// (id/title/poster), returned by preview_info without a detail fetch.
MangaInfo media_to_preview(const dto::Resource& resource);

/// Map a full Kitsu manga resource to MangaInfo. @p included is the envelope's
/// top-level "included" array (categories requested via ?include=categories),
/// folded into tags; pass an empty span when categories were not sideloaded.
MangaInfo media_to_info(const dto::Resource& resource,
                        std::span<const Tolerant<dto::Resource>> included = {});

/// Map an anime listing card, retaining its source identity and common metadata.
AnimeInfo anime_to_preview(const dto::Resource& media);

/// Map full anime metadata with sideloaded categories and external identities.
AnimeInfo anime_to_info(const dto::Resource& resource, std::span<const Tolerant<dto::Resource>> included = {});

} // namespace aniparse::parsers::kitsu
