/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/engines/booru/BooruEngine.hpp"

namespace aniparse::parsers::danbooru {

/// The shared Danbooru engine (REST `/posts.json` dialect: bare-array envelopes,
/// path-addressed ids, `order:` sort metatags, per-category tag mapping, pools via
/// `/pools/{id}.json` + `ordpool:`). A single stateless instance drives every
/// Danbooru getter. @see engines::BooruEngine
const engines::BooruEngine& engine();

} // namespace aniparse::parsers::danbooru
