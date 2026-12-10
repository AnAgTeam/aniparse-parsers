/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/engines/booru/BooruParser.hpp"
#include "aniparse/parsers/gelbooru/GelbooruEngine.hpp"

namespace aniparse::parsers {

/**
 * @brief Gelbooru (gelbooru.com) — a public, tag-indexed image board. The generic
 * booru parser bound to the Gelbooru site descriptor: unlike Danbooru its structured
 * DAPI is auth-walled, so the descriptor carries a static query-param credential model
 * (user_id + api_key) that BooruParser stamps into the config; media fetches carry a
 * Referer (hotlink protection, applied by the engine's mapping).
 */
class GelbooruParser final : public engines::DeclaredBooruParser<GelbooruParser> {
public:
    inline static constexpr engines::BooruSite site{
        .info = {.id = "Gelbooru", .name = "Gelbooru", .primary_language = "en"},
        .profile = {
            .id = default_profile_id,
            .name = "Default",
            .domains = {"gelbooru.com"},
            .mirrors = {"https://gelbooru.com"},
        },
        .media_referer = "https://gelbooru.com/", // img host hotlink-protects media
        .engine = &gelbooru::engine,
        .capabilities = capabilities_flags::supports_images_search | capabilities_flags::adult_source,
        .auth = engines::BooruStaticParamAuth{ .user_param = "user_id", .key_param = "api_key" },
    };
};

} // namespace aniparse::parsers
