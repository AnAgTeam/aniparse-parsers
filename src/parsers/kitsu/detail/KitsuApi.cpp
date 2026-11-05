/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/json/Json.hpp"
#include "aniparse/runtime/RequestContext.hpp"
#include "aniparse/utility/UrlPath.hpp"
#include "aniparse/utility/Time.hpp"

#include <boost/json.hpp>

#include <array>
#include <limits>
#include <type_traits>

namespace aniparse::parsers::kitsu {

namespace {
	/// The "attributes" object of a JSON:API resource, nullptr if absent.
	const boost::json::object* attributes_of(const boost::json::object& resource) {
		return aniparse::json::object_field(resource, "attributes");
	}

	/// Display title of a work: canonicalTitle, else titles.en / en_jp.
	std::string display_title(const boost::json::object& attributes) {
		if (std::string canonical = aniparse::json::str(attributes, "canonicalTitle");
		    !canonical.empty()) {
			return canonical;
		}
		const boost::json::object* titles = aniparse::json::object_field(attributes, "titles");
		if (!titles) {
			return {};
		}
		if (std::string en = aniparse::json::str(*titles, "en"); !en.empty()) {
			return en;
		}
		return aniparse::json::str(*titles, "en_jp");
	}

	/// Map a Kitsu media status string to the model's canonical aired-status name.
	AiredStatus map_status(std::string_view status) {
		if (status == "finished") {
			return AiredStatus{ .name = std::string(aired_status_released) };
		}
		if (status == "current") {
			return AiredStatus{ .name = std::string(aired_status_ongoing) };
		}
		if (status == "unreleased" || status == "upcoming" || status == "tba") {
			return AiredStatus{ .name = std::string(aired_status_announced) };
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
	std::optional<ExternalId> mapping_to_external_id(const boost::json::object& attributes, MediaKind kind) {
		const std::string site = aniparse::json::str(attributes, "externalSite");
		const std::string id   = aniparse::json::str(attributes, "externalId");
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

	template<class Info>
	void set_poster(Info& info, const boost::json::object& attributes) {
		const auto* poster = aniparse::json::object_field(attributes, "posterImage");
		if (!poster) {
			return;
		}
		const auto* dimensions = aniparse::json::object_field(
			aniparse::json::object_field(*poster, "meta"), "dimensions");
		Image image;
		for (const auto key : { "original", "large", "medium", "small", "tiny" }) {
			std::string url = aniparse::json::str(*poster, key);
			if (url.empty() || std::ranges::any_of(image.variants, [&](const ImageVariant& value) {
				return value.url == url;
			})) {
				continue;
			}
			ImageVariant variant{ .url = std::move(url) };
			if (const auto* size = aniparse::json::object_field(dimensions, key)) {
				const auto width = aniparse::json::integer(*size, "width");
				const auto height = aniparse::json::integer(*size, "height");
				if (width > 0 && height > 0 && width <= std::numeric_limits<int>::max()
				    && height <= std::numeric_limits<int>::max()) {
					variant.size = ImageResolution{ static_cast<int>(width), static_cast<int>(height) };
				}
			}
			image.variants.push_back(std::move(variant));
		}
		if (!image.variants.empty()) {
			info.common.previews.push_back(std::move(image));
		}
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

std::string_view get_api_base(const RequestContext& context) {
	return context.base_url(api_hosts());
}

Headers api_headers() {
	return Headers{
	    { "Accept",       std::string(media_type) },
	    { "Content-Type", std::string(media_type) },
	    { "User-Agent",   "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
	                      "(KHTML, like Gecko) Chrome/119.0.0.0 Safari/537.36" },
	};
}

const boost::json::object* data_object(const boost::json::value& envelope) {
	return aniparse::json::object_field(envelope.if_object(), "data");
}

const boost::json::array* data_array(const boost::json::value& envelope) {
	return aniparse::json::array_field(envelope.if_object(), "data");
}

std::size_t meta_count(const boost::json::value& envelope) {
	const boost::json::object* meta = aniparse::json::object_field(envelope.if_object(), "meta");
	return static_cast<std::size_t>(aniparse::json::integer(meta, "count"));
}

std::optional<std::string> extract_ref(std::string_view path) {
	if (!path.starts_with("/manga/") && !path.starts_with("/anime/")) return std::nullopt;
	return segment_after(path, path.starts_with("/anime/") ? "/anime/" : "/manga/");
}

namespace {
template<class Info>
Info make_preview(const boost::json::object& resource) {
	Info info;
	info.id = aniparse::json::str(resource, "id");
	const boost::json::object* attributes = attributes_of(resource);
	if (!attributes) {
		return info;
	}
	info.common.title = display_title(*attributes);
	const auto* titles = aniparse::json::object_field(*attributes, "titles");
	std::string canonical = aniparse::json::str(titles, "en_jp");
	if (canonical.empty()) {
		canonical = aniparse::json::str(*attributes, "canonicalTitle");
	}
	if (canonical.empty()) {
		canonical = aniparse::json::str(titles, "ja_jp");
	}
	if (!canonical.empty()) {
		info.common.canonical_title = std::move(canonical);
	}
	if (titles) {
		for (const auto& entry : *titles) {
			if (const auto* name = entry.value().if_string()) {
				info.common.add_alternative_title(std::string(*name), std::string(entry.key()));
			}
		}
	}
	if (const auto* names = aniparse::json::array_field(*attributes, "abbreviatedTitles")) {
		for (const auto& value : *names) {
			if (const auto* name = value.if_string()) {
				info.common.add_alternative_title(std::string(*name), "Abbreviation");
			}
		}
	}
	set_poster(info, *attributes);
	return info;
}

template<class Info>
Info make_info(const boost::json::object& resource, const boost::json::array* included) {
	namespace json = aniparse::json;

	Info info = make_preview<Info>(resource);
	const boost::json::object* attributes = attributes_of(resource);
	if (!attributes) {
		return info;
	}

	if (std::string synopsis = json::str(*attributes, "synopsis"); !synopsis.empty()) {
		info.common.description = AttributedText{ .text = std::move(synopsis) };
	}

	// averageRating is a 0-100 mean, delivered as a string.
	if (std::string rating = json::str(*attributes, "averageRating"); !rating.empty()) {
		if (double value = std::atof(rating.c_str()); value > 0.0) {
			info.common.rating = Rating::from_score(value, 100);
		}
	}

    info.common.status = map_status(json::str(*attributes, "status"));
    if (auto date = parse_iso8601(json::str(*attributes, "startDate")))
        info.common.release_time = ModelDate{.time = *date, .precision = DatePrecision::Day};

	if constexpr (std::is_same_v<Info, MangaInfo>) {
		if (long chapters = static_cast<long>(json::integer(*attributes, "chapterCount")); chapters > 0) {
			info.total_chapters = chapters;
		}
	}

	// Kitsu's coarsest maturity flag: the R18 age rating marks adult content.
	info.common.is_hentai = json::str(*attributes, "ageRating") == "R18";

	// Categories and mappings are sideloaded into the envelope's "included" array;
	// for a single-resource fetch those are exactly this manga's.
	if (included) {
		for (const boost::json::value& entry : *included) {
			const boost::json::object* resource_entry = entry.if_object();
			if (!resource_entry) {
				continue;
			}
			const std::string type = json::str(*resource_entry, "type");
			const boost::json::object* entry_attrs = json::object_field(*resource_entry, "attributes");
			if (!entry_attrs) {
				continue;
			}
			if (type == "categories") {
				if (std::string title = json::str(*entry_attrs, "title"); !title.empty()) {
					info.common.tags.push_back(Tag{ .name = std::move(title) });
				}
			} else if (type == "mappings") {
				if (std::optional<ExternalId> external = mapping_to_external_id(*entry_attrs, std::is_same_v<Info, AnimeInfo> ? MediaKind::Anime : MediaKind::Manga)) {
					info.common.external_ids.push_back(*std::move(external));
				}
			}
		}
	}

	return info;
}

} // namespace

MangaInfo media_to_preview(const boost::json::object& resource) { return make_preview<MangaInfo>(resource); }
MangaInfo media_to_info(const boost::json::object& resource, const boost::json::array* included) {
    return make_info<MangaInfo>(resource, included);
}
AnimeInfo anime_to_preview(const boost::json::object& resource) { return make_preview<AnimeInfo>(resource); }
AnimeInfo anime_to_info(const boost::json::object& resource, const boost::json::array* included) {
    auto info = make_info<AnimeInfo>(resource, included);
    const auto* attrs = attributes_of(resource);
    if (auto count = aniparse::json::integer(attrs, "episodeCount"); count > 0) info.total_episodes = count;
    if (auto minutes = aniparse::json::integer(attrs, "episodeLength"); minutes > 0)
        info.episode_duration = std::chrono::minutes(minutes);
    return info;
}

} // namespace aniparse::parsers::kitsu
