/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/utility/Number.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/utility/UrlPath.hpp"
#include "aniparse/utility/Time.hpp"

#include <boost/json.hpp>

#include <array>
#include <limits>
#include <type_traits>

namespace aniparse::parsers::kitsu {

namespace {
std::string title(const dto::Attributes& attributes, std::string_view key) {
	if (attributes.titles) {
		auto it = attributes.titles->find(std::string(key));
		if (it != attributes.titles->end())
			return it->second.value_or("");
	}
	return {};
}
std::string display_title(const dto::Attributes& attributes) {
	if (auto value = attributes.canonicalTitle.value_or(""); !value.empty())
		return value;
	if (auto value = title(attributes, "en"); !value.empty())
		return value;
	return title(attributes, "en_jp");
}

/// Map a Kitsu media status string to the model's canonical aired-status name.
AiredStatus map_status(std::string_view status) {
	if (status == "finished") {
		return AiredStatus{.name = std::string(aired_status_released)};
	}
	if (status == "current") {
		return AiredStatus{.name = std::string(aired_status_ongoing)};
	}
	if (status == "unreleased" || status == "upcoming" || status == "tba") {
		return AiredStatus{.name = std::string(aired_status_announced)};
	}
	return AiredStatus{};
	}

	/// One sideloaded "mappings" resource -> an ExternalId, or nullopt when it names
	/// a vocabulary the core does not, or Kitsu's own id (which is this getter's
	/// identity, not an id on another site).
	///
	/// Kitsu spells the site as "<site>/<kind>" ("myanimelist/manga") or bare
	/// ("mangaupdates"); only the site half selects the namespace, and the kind is
	/// supplied by the owning getter.
    std::optional<ExternalId> mapping_to_external_id(const dto::Attributes& attributes, MediaKind kind) {
	    const std::string site = attributes.externalSite.value_or("");
	    const std::string id   = attributes.externalId.value_or("");
	    if (site.empty() || id.empty()) {
		    return std::nullopt;
	    }
	    const std::string_view vocabulary = std::string_view(site).substr(0, site.find('/'));

		std::string_view ns;
		if (vocabulary == "myanimelist")       ns = id_namespaces::mal;
		else if (vocabulary == "anilist")      ns = id_namespaces::anilist;
		else if (vocabulary == "anidb")        ns = id_namespaces::anidb;
		else if (vocabulary == "mangaupdates") ns = id_namespaces::mangaupdates;
		else return std::nullopt;

		return ExternalId{ .ns = std::string(ns), .kind = kind, .id = id };
    }

    template <class Info>
    void set_poster(Info& info, const dto::Attributes& attributes) {
	    if (!attributes.posterImage)
		    return;
	    const auto& poster = *attributes.posterImage;
	    Image image;
	    for (const auto& [key, value] : {std::pair{"original", &poster.original},
	                                     {"large", &poster.large},
	                                     {"medium", &poster.medium},
	                                     {"small", &poster.small},
	                                     {"tiny", &poster.tiny}}) {
		    auto url = value->value_or("");
		    if (url.empty() || std::ranges::any_of(image.variants,
		                                           [&](const ImageVariant& item) { return item.url == url; }))
			    continue;
		    ImageVariant variant{.url = std::move(url)};
		    if (poster.meta && poster.meta->dimensions) {
			    auto it = poster.meta->dimensions->find(key);
			    if (it != poster.meta->dimensions->end() && it->second) {
				    const auto width  = it->second->width.value_or(0);
				    const auto height = it->second->height.value_or(0);
				    if (width > 0 && height > 0)
					    variant.size = ImageResolution{width, height};
			    }
		    }
		    image.variants.push_back(std::move(variant));
	    }
	    if (!image.variants.empty())
		    info.common.previews.push_back(std::move(image));
    }

} // namespace

std::span<const std::string_view> api_hosts() {
	using namespace std::string_view_literals;
	// kitsu.io primary, kitsu.app fallback (verified live; the brand migrated to
	// kitsu.app). A live catalog override can reorder/replace them.
	static constexpr std::array hosts = {
	    "https://kitsu.io/api/edge"sv,
	    "https://kitsu.app/api/edge"sv,
	};
	return hosts;
}

std::optional<std::string> extract_ref(std::string_view path) {
	if (!path.starts_with("/manga/") && !path.starts_with("/anime/")) return std::nullopt;
	return segment_after(path, path.starts_with("/anime/") ? "/anime/" : "/manga/");
}

namespace {
template <class Info>
Info make_preview(const dto::Resource& resource) {
	Info info;
	info.id                = resource.id;
	const auto* attributes = resource.attributes ? &*resource.attributes : nullptr;
	if (!attributes) {
		return info;
	}
	info.common.title = display_title(*attributes);
	const auto& titles    = attributes->titles;
	std::string canonical = title(*attributes, "en_jp");
	if (canonical.empty()) {
		canonical = attributes->canonicalTitle.value_or("");
	}
	if (canonical.empty()) {
		canonical = title(*attributes, "ja_jp");
	}
	if (!canonical.empty()) {
		info.common.canonical_title = std::move(canonical);
	}
	if (titles) {
		for (const auto& [key, name] : *titles) {
			if (name)
				info.common.add_alternative_title(*name, key);
		}
	}
	if (attributes->abbreviatedTitles) {
		for (const auto& name : *attributes->abbreviatedTitles) {
			if (name)
				info.common.add_alternative_title(*name, "Abbreviation");
		}
	}
	set_poster(info, *attributes);
	return info;
}

template <class Info>
Info make_info(const dto::Resource& resource, std::span<const Tolerant<dto::Resource>> included) {
	namespace json = aniparse::json;

	Info info = make_preview<Info>(resource);
	const auto* attributes = resource.attributes ? &*resource.attributes : nullptr;
	if (!attributes) {
		return info;
	}

	if (std::string synopsis = attributes->synopsis.value_or(""); !synopsis.empty()) {
		info.common.description = AttributedText{ .text = std::move(synopsis) };
	}

	// averageRating is a 0-100 mean, delivered as a string.
	constexpr int rating_scale = 100;
	if (std::string rating = attributes->averageRating.value_or(""); !rating.empty()) {
		if (auto value = number::parse<double>(rating); value && *value >= 0 && *value <= rating_scale) {
			info.common.rating = Rating::from_score(*value, rating_scale);
		}
	}

	info.common.status = map_status(attributes->status.value_or(""));
	if (auto date = parse_iso8601(attributes->startDate.value_or("")))
		info.common.release_time = ModelDate{.time = *date, .precision = DatePrecision::Day};

	if constexpr (std::is_same_v<Info, MangaInfo>) {
		if (const auto& chapters = attributes->chapterCount; chapters && *chapters >= 0) {
			info.total_chapters = *chapters;
		}
	}

	// Kitsu's coarsest maturity flag: the R18 age rating marks adult content.
	info.common.is_hentai = attributes->ageRating.value_or("") == "R18";

	// Categories and mappings are sideloaded into the envelope's "included" array;
	// for a single-resource fetch those are exactly this manga's.
	for (const auto& entry : included) {
		if (!entry || !entry->attributes)
			continue;
		const auto& attrs = *entry->attributes;
		if (entry->type == "categories") {
			if (auto name = attrs.title.value_or(""); !name.empty())
				info.common.tags.push_back(Tag{.name = std::move(name)});
		} else if (entry->type == "mappings") {
			if (auto external = mapping_to_external_id(attrs,
			                                           std::is_same_v<Info, AnimeInfo> ? MediaKind::Anime : MediaKind::Manga))
				info.common.external_ids.push_back(std::move(*external));
		}
	}

	return info;
}

} // namespace

MangaInfo media_to_preview(const dto::Resource& resource) { return make_preview<MangaInfo>(resource); }
MangaInfo media_to_info(const dto::Resource& resource, std::span<const Tolerant<dto::Resource>> included) {
	return make_info<MangaInfo>(resource, included);
}
AnimeInfo anime_to_preview(const dto::Resource& resource) { return make_preview<AnimeInfo>(resource); }
AnimeInfo anime_to_info(const dto::Resource& resource, std::span<const Tolerant<dto::Resource>> included) {
	auto info         = make_info<AnimeInfo>(resource, included);
	const auto* attrs = resource.attributes ? &*resource.attributes : nullptr;
	if (attrs && attrs->episodeCount && *attrs->episodeCount >= 0) {
		info.total_episodes = *attrs->episodeCount;
	}
	if (auto minutes = (attrs ? attrs->episodeLength.value_or(0) : 0); minutes > 0)
		info.episode_duration = std::chrono::minutes(minutes);
	return info;
}

} // namespace aniparse::parsers::kitsu
