/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/manga/MangaGetter.hpp"
#include "aniparse/anime/AnimeInfo.hpp"
#include "aniparse/parsers/anilist/detail/AniListModels.hpp"
#include <aniparse/runtime/DecodeResponse.hpp>

#include <boost/json.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aniparse::parsers::anilist {

/// AniList's GraphQL host(s). A single official endpoint today, but declared as
/// the parser's mirror set (@see ParserProfile::mirrors) and consumed through
/// RequestContext::base_url, so if the endpoint ever moves a live catalog
/// override can point at the new host without shipping a new binary.
std::span<const std::string_view> api_hosts();

/// Serialize a GraphQL POST body: {"query": <query>, "variables": <variables>}.
std::string graphql_body(std::string_view query, boost::json::object variables);

template<class Context>
Result<void> check_response_errors(const boost::json::value& envelope, const Context& context) {
    auto errors = aniparse::decode_response<dto::Errors>(envelope, "Invalid AniList error envelope", context);
    if (!errors) {
        return unexpected(std::move(errors.error()));
    }
    if (!errors->errors || errors->errors->empty()) {
        return {};
    }

    auto message = std::move(errors->errors->front().message);
    if (message.empty()) {
        message = "AniList returned a GraphQL error";
    }
    return make_request_error(RequestErrorCode::UnexpectedResponse,
        std::move(message), std::nullopt, boost::json::serialize(envelope));
}

/**
 * @brief Decode a GraphQL response into the requested source model.
 * @tparam T The model under the response's data field.
 * @tparam Context A Boost.JSON conversion context, optionally json::Strict.
 * @param envelope The parsed response, borrowed only for this call.
 * @param context Conversion settings forwarded to all nested fields.
 * @return Owned data or UnexpectedResponse with server/conversion diagnostics.
 * @note Checks GraphQL errors before decoding possibly incomplete data. Error
 *       bodies contain reserialized JSON, not the original HTTP bytes.
 */
template<class T, class Context = json::DefaultContext>
Result<T> decode_response(const boost::json::value& envelope, const Context& context = {}) {
    auto status = check_response_errors(envelope, context);
    if (!status) {
        return unexpected(std::move(status.error()));
    }
	auto response = aniparse::decode_response<dto::Response<T>>(envelope, "Invalid AniList response data", context);
	if (!response)
		return unexpected(std::move(response.error()));
	return std::move(response->data);
}

/// The numeric media id in an AniList anime or manga URL path, if any.
std::optional<int> extract_media_id(std::string_view path);

/// Display title of a Media object: english, else romaji, else native.
std::string display_title(const dto::MediaPreview& media);

/// Map a short AniList Media object (id/title/coverImage) to a preview MangaInfo,
/// returned by preview_info without a detail fetch.
MangaInfo media_to_preview(const dto::MediaPreview& media);

/// Map a full AniList Media object to MangaInfo (description/genres/tags/staff/
/// rating/status/chapters/cover).
MangaInfo media_to_info(const dto::Media& media);

/// Map an anime listing card, retaining its source identity and common metadata.
AnimeInfo anime_to_preview(const dto::MediaPreview& media);

/// Map full anime metadata, including episode count, duration and broadcast season.
AnimeInfo anime_to_info(const dto::Media& media);

} // namespace aniparse::parsers::anilist
