/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"
#include "aniparse/json/Json.hpp"
#include "aniparse/runtime/RequestContext.hpp"
#include "aniparse/utility/HtmlText.hpp"
#include "aniparse/utility/UrlPath.hpp"

#include <boost/json.hpp>

#include <array>

namespace aniparse::parsers::anilist {

namespace {
	/// Map an AniList MediaStatus to the model's canonical aired-status name.
	/// RELEASING/HIATUS read as ongoing; NOT_YET_RELEASED as announced; FINISHED
	/// as released; CANCELLED (and anything unknown) falls through to Other.
	AiredStatus map_status(std::string_view status) {
		if (status == "FINISHED") {
			return AiredStatus{ .name = std::string(aired_status_released) };
		}
		if (status == "RELEASING" || status == "HIATUS") {
			return AiredStatus{ .name = std::string(aired_status_ongoing) };
		}
		if (status == "NOT_YET_RELEASED") {
			return AiredStatus{ .name = std::string(aired_status_announced) };
		}
		return AiredStatus{};
	}

	/// The cross-source anchor AniList knows: the MyAnimeList id it cross-references.
	/// A manga-catalog id — the work's anime is a different entry with unrelated
	/// ids, reachable through the Media relations, not by reusing this one. Absent
	/// for entries MyAnimeList does not carry, and then nothing is emitted.
	///
	/// AniList's own id is deliberately NOT emitted: an ExternalId says where else
	/// this item lives, and "this AniList item is also on AniList" says nothing. The
	/// id is already MangaInfo::id, and a consumer that needs to reopen the item holds
	/// the getter's serialize() handle, which is the identity that survives a restart.
	void set_external_ids(MangaInfo& info, const boost::json::object& media) {
		namespace json = aniparse::json;

		if (long mal = static_cast<long>(json::integer(media, "idMal")); mal > 0) {
			info.common.external_ids.push_back(ExternalId{
			    .ns   = std::string(id_namespaces::mal),
			    .kind = MediaKind::Manga,
			    .id   = std::to_string(mal),
			});
		}
	}

	void set_titles(MangaInfo& info, const boost::json::object& media) {
		const auto* titles = aniparse::json::object_field(media, "title");
		std::string canonical = aniparse::json::str(titles, "romaji");
		if (canonical.empty()) {
			canonical = aniparse::json::str(titles, "native");
		}
		if (!canonical.empty()) {
			info.common.canonical_title = std::move(canonical);
		}
		for (const auto key : { "romaji", "english", "native" }) {
			info.common.add_alternative_title(aniparse::json::str(titles, key), key);
		}
		if (const auto* synonyms = aniparse::json::array_field(media, "synonyms")) {
			for (const auto& value : *synonyms) {
				if (const auto* name = value.if_string()) {
					info.common.add_alternative_title(std::string(*name));
				}
			}
		}
	}

	void set_cover(MangaInfo& info, const boost::json::object& media, std::string_view preferred_size) {
		const auto* cover = aniparse::json::object_field(media, "coverImage");
		if (!cover) {
			return;
		}
		Image image;
		for (const std::string_view key : { preferred_size, std::string_view("extraLarge"),
		                                  std::string_view("large"), std::string_view("medium") }) {
			std::string url = aniparse::json::str(*cover, key);
			if (url.empty() || std::ranges::any_of(image.variants, [&](const ImageVariant& value) {
				return value.url == url;
			})) {
				continue;
			}
			// AniList supplies size labels, not exact pixel dimensions.
			image.variants.push_back({ .url = std::move(url) });
		}
		if (!image.variants.empty()) {
			info.common.previews.push_back(std::move(image));
		}
	}

} // namespace

std::span<const std::string_view> api_hosts() {
	using namespace std::string_view_literals;
	// One official endpoint today; a live catalog override can supersede it.
	static constexpr std::array hosts = {
	    "https://graphql.anilist.co"sv,
	};
	return hosts;
}

std::string_view get_api_base(const RequestContext& context) {
	return context.base_url(api_hosts());
}

Headers api_headers() {
	return Headers{
	    { "Content-Type", "application/json" },
	    { "Accept",       "application/json" },
	    { "User-Agent",   "Mozilla/5.0 (Linux; Android 13) AppleWebKit/537.36 "
	                      "(KHTML, like Gecko) Chrome/119.0.0.0 Mobile Safari/537.36" },
	};
}

std::string graphql_body(std::string_view query, boost::json::object variables) {
	boost::json::object body;
	body["query"]     = boost::json::string(query);
	body["variables"] = std::move(variables);
	return boost::json::serialize(body);
}

const boost::json::object* graphql_data(const boost::json::value& envelope) {
	return aniparse::json::object_field(envelope.if_object(), "data");
}

std::string graphql_error(const boost::json::value& envelope) {
	const boost::json::object* root = envelope.if_object();
	if (!root) {
		return {};
	}
	const boost::json::array* errors = aniparse::json::array_field(root, "errors");
	if (!errors || errors->empty()) {
		return {};
	}
	const boost::json::object* first = errors->front().if_object();
	return first ? aniparse::json::str(*first, "message") : std::string{};
}

std::optional<int> extract_media_id(std::string_view path) {
	if (auto id = numeric_after(path, "/manga/")) {
		return static_cast<int>(*id);
	}
	return std::nullopt;
}

std::string display_title(const boost::json::object& media) {
	const boost::json::object* title = aniparse::json::object_field(media, "title");
	if (!title) {
		return {};
	}
	if (std::string english = aniparse::json::str(*title, "english"); !english.empty()) {
		return english;
	}
	if (std::string romaji = aniparse::json::str(*title, "romaji"); !romaji.empty()) {
		return romaji;
	}
	return aniparse::json::str(*title, "native");
}

MangaInfo media_to_preview(const boost::json::object& media) {
	MangaInfo info;
	if (const auto id = aniparse::json::integer(media, "id"); id > 0) {
		info.id = std::to_string(id);
	}
	info.common.title = display_title(media);
	set_titles(info, media);
	set_external_ids(info, media);
	set_cover(info, media, "large");
	return info;
}

MangaInfo media_to_info(const boost::json::object& media) {
	namespace json = aniparse::json;

	MangaInfo info;
	if (const auto id = json::integer(media, "id"); id > 0) {
		info.id = std::to_string(id);
	}
	info.common.title = display_title(media);
	set_titles(info, media);
	set_external_ids(info, media);

	if (const std::string description = json::str(media, "description"); !description.empty()) {
		info.common.description = text::from_html(description);
	}

	set_cover(info, media, "extraLarge");

	// genres (array of plain strings) and tags ({name}) both fold into tags.
	//
	// A genre carries its name as its ref: AniList filters genre_in BY NAME, so the
	// name IS the search token — the same value load_search_capabilities advertises as the
	// option's key. That is Tag::ref's contract, and it lets a genre off a manga drop
	// straight back into a search.
	//
	// An AniList "tag" is a different axis (tag_in), which this parser does not
	// advertise as a filter. Its ref stays empty, which is exactly what an empty ref
	// means: this tag is not searchable here.
	if (const boost::json::array* genres = json::array_field(media, "genres")) {
		for (const boost::json::value& genre : *genres) {
			if (const boost::json::string* name = genre.if_string(); name && !name->empty()) {
				std::string label(name->c_str(), name->size());
				info.common.tags.push_back(Tag{ .name = label, .ref = std::move(label) });
			}
		}
	}
	if (const boost::json::array* tags = json::array_field(media, "tags")) {
		for (const boost::json::value& entry : *tags) {
			const boost::json::object* tag = entry.if_object();
			if (!tag) {
				continue;
			}
			if (std::string name = json::str(*tag, "name"); !name.empty()) {
				info.common.tags.push_back(Tag{ .name = std::move(name) });
			}
		}
	}

	// staff edges: role "Story" -> author, "Art" -> artist (a "Story & Art"
	// credit hits both). First credit of each kind wins.
	if (const boost::json::object* staff = json::object_field(media, "staff")) {
		if (const boost::json::array* edges = json::array_field(*staff, "edges")) {
			for (const boost::json::value& entry : *edges) {
				const boost::json::object* edge = entry.if_object();
				if (!edge) {
					continue;
				}
				std::string name;
				if (const boost::json::object* node = json::object_field(*edge, "node")) {
					name = json::str(json::object_field(*node, "name"), "full");
				}
				if (name.empty()) {
					continue;
				}
				const std::string role = json::str(*edge, "role");
				if (role.find("Story") != std::string::npos && info.author.name.empty()) {
					info.author = RelatedUser{ .name = name };
				}
				if (role.find("Art") != std::string::npos && info.artist.name.empty()) {
					info.artist = RelatedUser{ .name = name };
				}
			}
		}
	}

	// averageScore is a 0-100 mean.
	if (long score = static_cast<long>(json::integer(media, "averageScore")); score > 0) {
		info.common.rating = Rating::from_score(static_cast<double>(score), 100);
	}

	info.common.status = map_status(json::str(media, "status"));

	if (long chapters = static_cast<long>(json::integer(media, "chapters")); chapters > 0) {
		info.total_chapters = chapters;
	}

	info.common.is_hentai = json::boolean(media, "isAdult");
	return info;
}

} // namespace aniparse::parsers::anilist
