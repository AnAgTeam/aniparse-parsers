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
#include <charconv>
#include <type_traits>

namespace aniparse::parsers::anilist {

namespace {
    std::optional<ModelDate> release_date(const boost::json::object& media) {
        const auto* date = aniparse::json::object_field(media, "startDate");
        auto year = aniparse::json::integer(date, "year");
        auto month = aniparse::json::integer(date, "month");
        auto day = aniparse::json::integer(date, "day");
        auto precision = DatePrecision::Day;
        if (year <= 0 || year > int(std::chrono::year::max())) return std::nullopt;
        if (month == 0) { month = 1; precision = DatePrecision::Year; }
        else if (day == 0) precision = DatePrecision::Month;
        if (day == 0) day = 1;
        if (month < 1 || month > 12 || day < 1 || day > 31) return std::nullopt;
        const std::chrono::year_month_day value{std::chrono::year(static_cast<int>(year)),
            std::chrono::month(static_cast<unsigned>(month)), std::chrono::day(static_cast<unsigned>(day))};
        if (!value.ok()) return std::nullopt;
        return ModelDate{.time = std::chrono::sys_days(value), .precision = precision};
    }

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

    // MyAnimeList IDs refer to the same medium as this entry. Adaptation IDs
    // belong to RelatedWork, never to this item's external identity list.
	template<class Info>
	void set_external_ids(Info& info, const boost::json::object& media) {
		namespace json = aniparse::json;

		if (long mal = static_cast<long>(json::integer(media, "idMal")); mal > 0) {
			info.common.external_ids.push_back(ExternalId{
			    .ns   = std::string(id_namespaces::mal),
			    .kind = std::is_same_v<Info, AnimeInfo> ? MediaKind::Anime : MediaKind::Manga,
			    .id   = std::to_string(mal),
			});
		}
	}

	template<class Info>
	void set_titles(Info& info, const boost::json::object& media) {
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

	template<class Info>
	void set_cover(Info& info, const boost::json::object& media, std::string_view preferred_size) {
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
    if (!path.starts_with("/manga/") && !path.starts_with("/anime/")) return std::nullopt;
    auto token = segment_after(path, path.starts_with("/anime/") ? "/anime/" : "/manga/");
    if (!token) return std::nullopt;
    int id = 0;
    const auto [end, ec] = std::from_chars(token->data(), token->data() + token->size(), id);
    if (ec != std::errc{} || end != token->data() + token->size() || id <= 0) return std::nullopt;
    return id;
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

namespace {
template<class Info>
Info make_preview(const boost::json::object& media) {
	Info info;
	if (const auto id = aniparse::json::integer(media, "id"); id > 0) {
		info.id = std::to_string(id);
	}
	info.common.title = display_title(media);
	set_titles(info, media);
	set_external_ids(info, media);
	set_cover(info, media, "large");
	return info;
}

template<class Info>
Info make_info(const boost::json::object& media) {
	namespace json = aniparse::json;

	Info info;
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

	if constexpr (std::is_same_v<Info, MangaInfo>) {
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

	}

	// averageScore is a 0-100 mean.
	if (long score = static_cast<long>(json::integer(media, "averageScore")); score > 0) {
		info.common.rating = Rating::from_score(static_cast<double>(score), 100);
	}

	info.common.status = map_status(json::str(media, "status"));
	info.common.release_time = release_date(media);

	if constexpr (std::is_same_v<Info, MangaInfo>) {
		if (long chapters = static_cast<long>(json::integer(media, "chapters")); chapters > 0) {
			info.total_chapters = chapters;
		}
	}

	info.common.is_hentai = json::boolean(media, "isAdult");
	return info;
}

} // namespace

MangaInfo media_to_preview(const boost::json::object& media) { return make_preview<MangaInfo>(media); }
MangaInfo media_to_info(const boost::json::object& media) { return make_info<MangaInfo>(media); }
AnimeInfo anime_to_preview(const boost::json::object& media) { return make_preview<AnimeInfo>(media); }
AnimeInfo anime_to_info(const boost::json::object& media) {
    auto info = make_info<AnimeInfo>(media);
    namespace json = aniparse::json;
    if (auto count = json::integer(media, "episodes"); count > 0) info.total_episodes = count;
    if (auto minutes = json::integer(media, "duration"); minutes > 0)
        info.episode_duration = std::chrono::minutes(minutes);
    const auto year = json::integer(media, "seasonYear");
    if (year > 0 && year <= int(std::chrono::year::max())) info.year = std::chrono::year(static_cast<int>(year));
    const auto season = json::str(media, "season");
    if (season == "WINTER") info.season = AnimeSeason::Winter;
    else if (season == "SPRING") info.season = AnimeSeason::Spring;
    else if (season == "SUMMER") info.season = AnimeSeason::Summer;
    else if (season == "FALL") info.season = AnimeSeason::Fall;
    if (!info.common.release_time && year > 0 && year <= int(std::chrono::year::max())) {
        // AniList seasons use calendar quarters; each date marks its first day.
        const auto month = season == "WINTER" ? std::chrono::January
                         : season == "SPRING" ? std::chrono::April
                         : season == "SUMMER" ? std::chrono::July
                         : season == "FALL" ? std::chrono::October : std::chrono::January;
        info.common.release_time = ModelDate{
            .time = std::chrono::sys_days{info.year / month / 1},
            .precision = info.season ? DatePrecision::Quarter : DatePrecision::Year,
        };
    }
    return info;
}

} // namespace aniparse::parsers::anilist
