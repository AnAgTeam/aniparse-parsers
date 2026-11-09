/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/net/Headers.hpp"
#include "aniparse/manga/MangaGetter.hpp"
#include "aniparse/anime/AnimeInfo.hpp"

#include <boost/json.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aniparse {
class RequestContext;
}

namespace aniparse::parsers::kitsu {

/// Kitsu's public JSON:API host(s), in fallback order. The brand migrated
/// kitsu.io -> kitsu.app (media already on media.kitsu.app), so the API host is
/// declared as the parser's mirror set (@see ParserProfile::mirrors) and consumed
/// through RequestContext::base_url — a live catalog override can switch hosts
/// without a new binary. Both edges serve the same data today.
std::span<const std::string_view> api_hosts();

/// The API base URL to fetch from for this context: a live catalog override for
/// this parser if present, else the built-in host at the selected alt-link index
/// (clamped). Valid while @p context lives. @see api_hosts
std::string_view get_api_base(const RequestContext& context);

/// JSON:API media type — used as both Accept and Content-Type.
inline constexpr std::string_view media_type = "application/vnd.api+json";

/// JSON:API Accept/Content-Type headers. User-Agent is supplied by the consumer.
Headers api_headers();

/// A JSON:API single-resource envelope is {"data": {...}}. Pull "data" out as an
/// object, nullptr if the shape does not match.
const boost::json::object* data_object(const boost::json::value& envelope);

/// A JSON:API collection envelope is {"data": [...]}. Pull "data" out as an array.
const boost::json::array* data_array(const boost::json::value& envelope);

/// Total resource count from {"meta":{"count":N}}, 0 if absent.
std::size_t meta_count(const boost::json::value& envelope);

/// The numeric ID or slug in a Kitsu anime or manga URL path, if present.
std::optional<std::string> extract_ref(std::string_view path);

/// Map a Kitsu manga resource (id + attributes) to a preview MangaInfo
/// (id/title/poster), returned by preview_info without a detail fetch.
MangaInfo media_to_preview(const boost::json::object& resource);

/// Map a full Kitsu manga resource to MangaInfo. @p included is the envelope's
/// top-level "included" array (categories requested via ?include=categories),
/// folded into tags; pass nullptr when categories were not sideloaded.
MangaInfo media_to_info(const boost::json::object& resource,
                        const boost::json::array* included);

/// Map an anime listing card, retaining its source identity and common metadata.
AnimeInfo anime_to_preview(const boost::json::object& media);

/// Map full anime metadata with sideloaded categories and external identities.
AnimeInfo anime_to_info(const boost::json::object& resource, const boost::json::array* included);

} // namespace aniparse::parsers::kitsu
