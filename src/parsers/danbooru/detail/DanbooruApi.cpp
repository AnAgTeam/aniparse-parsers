/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/parsers/danbooru/detail/DanbooruApi.hpp"
#include "aniparse/utility/UrlPath.hpp"

#include <boost/json.hpp>

namespace aniparse::parsers::danbooru {

namespace {
	namespace json = aniparse::json;

	/// The five tag-category fields Danbooru pre-splits a post's tag string into.
	/// Every entry becomes a Tag whose ref is the raw underscored token that
	/// round-trips straight back into a `tags=` search (the token-as-key invariant).
    void append_tags(std::vector<Tag>& tags, std::string_view names) {
	    std::size_t start = 0;
	    while (start < names.size()) {
			std::size_t end = names.find(' ', start);
			if (end == std::string_view::npos) {
				end = names.size();
			}
			if (end > start) {
				std::string token(names.substr(start, end - start));
				tags.push_back(Tag{ .name = token, .ref = token });
			}
			start = end + 1;
		}
    }

    /// A booru post has no title of its own; synthesize one from the character and
    /// copyright tags ("hatsune_miku (vocaloid)"), falling back to "#<id>".
    std::string synthesize_title(const dto::Post& post, ImageContainerID id) {
	    std::string character = post.tag_string_character.value_or("");
	    std::string copyright = post.tag_string_copyright.value_or("");
	    // Keep only the first tag of each field for a short, readable label.
	    auto first_token = [](std::string_view s) {
			std::size_t space = s.find(' ');
			return std::string(space == std::string_view::npos ? s : s.substr(0, space));
		};
		std::string title;
		if (!character.empty()) {
			title = first_token(character);
		}
		if (!copyright.empty()) {
			std::string series = first_token(copyright);
			title = title.empty() ? series : title + " (" + series + ")";
		}
		if (title.empty()) {
			title = "#" + std::to_string(id);
		}
		return title;
    }

    /// A media_asset.variants[] entry with the given file type, if the post has one
    /// — used to pick a playable url for ugoira (whose top-level file_url is a zip).
    std::string variant_url(const dto::Post& post, std::string_view type) {
	    if (!post.media_asset || !post.media_asset->variants)
		    return {};
	    for (const auto& variant : *post.media_asset->variants) {
		    if (variant && variant->type == type)
			    return variant->url.value_or("");
	    }
	    return {};
    }
} // namespace

Headers api_headers() {
	return Headers{
	    { "User-Agent", "aniparse-parsers/0.1 (+https://github.com/aniparse)" },
	};
}

std::optional<ImageContainerID> extract_post_id(std::string_view path) {
	if (auto id = numeric_after(path, "/posts/")) {
		return static_cast<ImageContainerID>(*id);
	}
	return std::nullopt;
}

std::optional<ImageContainerID> extract_pool_id(std::string_view path) {
	if (auto id = numeric_after(path, "/pools/")) {
		return static_cast<ImageContainerID>(*id);
	}
	return std::nullopt;
}

ImageItemKind derive_kind(std::string_view file_ext) {
	if (file_ext == "webm" || file_ext == "mp4") {
		return ImageItemKind::Video;
	}
	// zip = ugoira: a frame archive, animated but not directly playable.
	if (file_ext == "gif" || file_ext == "zip") {
		return ImageItemKind::Animated;
	}
	return ImageItemKind::Still;
}

ImageContainerInfo post_to_container_info(const dto::Post& post) {
	ImageContainerInfo info;
	info.id           = static_cast<ImageContainerID>(post.id);
	info.common.title = synthesize_title(post, info.id);

	append_tags(info.common.tags, post.tag_string_artist.value_or(""));
	append_tags(info.common.tags, post.tag_string_copyright.value_or(""));
	append_tags(info.common.tags, post.tag_string_character.value_or(""));
	append_tags(info.common.tags, post.tag_string_general.value_or(""));
	append_tags(info.common.tags, post.tag_string_meta.value_or(""));

	// Copyright is a space-separated list; a post can derive from several franchises,
	// so surface every one (primary — the same token the title uses — lands first).
	if (std::string copyright = post.tag_string_copyright.value_or(""); !copyright.empty()) {
		for (std::size_t start = 0; start < copyright.size();) {
			const std::size_t space = copyright.find(' ', start);
			const std::size_t end = space == std::string::npos ? copyright.size() : space;
			if (end > start) {
				std::string name = copyright.substr(start, end - start);
				info.common.series.push_back(Series{ .name = name, .ref = name });
			}
			start = end + 1;
		}
	}

	if (std::string preview = post.preview_file_url.value_or(""); !preview.empty()) {
		info.common.previews.push_back(Image{ .variants = { ImageVariant{ .url = std::move(preview) } }});
	}

	// Opaque change marker: the post's last-updated stamp. Compared only for
	// equality, so the raw string (tz + millisecond fraction) rides as-is.
	info.common.revision = post.updated_at.value_or("");

	// Danbooru rating is g/s/q/e; explicit is the source's own hentai marker.
	std::string rating    = post.rating.value_or("");
	info.common.is_hentai = rating == "e";
	if (rating == "q" || rating == "e") {
		info.common.age_restriction = 18;
	}

	// A post is a container-of-one.
	info.total_items = 1;
	return info;
}

std::optional<ImageItem> post_to_item(const dto::Post& post) {
	std::string file_url = post.file_url.value_or("");
	std::string file_ext = post.file_ext.value_or("");

	// Banned/deleted posts carry no servable file — no media leaf to yield.
	if (file_url.empty()) {
		return std::nullopt;
	}

	ImageItemKind kind = derive_kind(file_ext);

	// Ugoira's top-level file is a zip of frames; swap in a playable sample
	// (webm) variant when the API exposes one so the leaf is directly renderable.
	if (file_ext == "zip") {
		if (std::string sample = variant_url(post, "sample"); !sample.empty()) {
			file_url = std::move(sample);
			kind = ImageItemKind::Video;
		}
	}

	ImageItem item;
	item.image.variants.push_back(ImageVariant{ .url = std::move(file_url) });
	item.kind = kind;

	int width  = static_cast<int>(post.image_width.value_or(0));
	int height = static_cast<int>(post.image_height.value_or(0));
	if (width > 0 && height > 0) {
		item.image.variants.front().size = ImageResolution{ .width = width, .height = height };
	}

	// A thumbnail distinct from the media, useful as a poster for non-stills.
	if (kind != ImageItemKind::Still) {
		if (std::string preview = post.preview_file_url.value_or(""); !preview.empty()) {
			item.poster = Image{ .variants = { ImageVariant{ .url = std::move(preview) } }};
		}
	}

	// cdn.donmai.us serves the file to a bare header-less GET (verified live), so
	// no Referer is needed — item.image.headers stays empty.
	return item;
}

ImageContainerInfo pool_to_container_info(const dto::Pool& pool) {
	ImageContainerInfo info;
	info.id                      = static_cast<ImageContainerID>(pool.id);
	// A pool has a name of its own (unlike a post), so no title synthesis needed.
	info.common.title            = pool.name.value_or("");
	info.common.description.text = pool.description.value_or("");
	// The pool states its size up front; items() pages through that many posts.
	info.total_items             = static_cast<long>(pool.post_count);
	info.common.revision         = pool.updated_at.value_or("");
	return info;
}

} // namespace aniparse::parsers::danbooru
