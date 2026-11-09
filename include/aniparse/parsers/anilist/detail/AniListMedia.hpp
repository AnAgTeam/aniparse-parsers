/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"

namespace aniparse::parsers::anilist {

/// Fetch and decode full media metadata; arguments are owned by the task.
RequestTask<dto::Media> load_media(RequestContext context, int id, MediaKind kind);
/// Fetch a page of source-declared relations, including restorable cross-media handles.
RequestTask<PageResults<RelatedWork>> load_related(RequestContext context, int id,
                                                MediaKind kind, GetFilters filters);
} // namespace aniparse::parsers::anilist
