/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"
#include "aniparse/utility/HtmlText.hpp"
#include "aniparse/utility/UrlPath.hpp"

#include <algorithm>

#include <array>
#include <charconv>
#include <type_traits>

namespace aniparse::parsers::anilist {

namespace {
    std::optional<ModelDate> release_date(const Tolerant<dto::FuzzyDate>& date) {
        if (!date) return std::nullopt;
        auto year = date->year.value_or(0);
        auto month = date->month.value_or(0);
        auto day = date->day.value_or(0);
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
	void set_external_ids(Info& info, const dto::MediaPreview& media) {
		if (const auto mal = media.idMal.value_or(0); mal > 0) {
			info.common.external_ids.push_back(ExternalId{
			    .ns   = std::string(id_namespaces::mal),
			    .kind = std::is_same_v<Info, AnimeInfo> ? MediaKind::Anime : MediaKind::Manga,
			    .id   = std::to_string(mal),
			});
		}
	}

	template<class Info>
	void set_titles(Info& info, const dto::MediaPreview& media) {
        const auto& titles = media.title;
        std::string canonical = titles.romaji.value_or("");
        if (canonical.empty()) {
            canonical = titles.native.value_or("");
        }
        if (!canonical.empty()) {
            info.common.canonical_title = std::move(canonical);
        }
        info.common.add_alternative_title(titles.romaji.value_or(""), "romaji");
        info.common.add_alternative_title(titles.english.value_or(""), "english");
        info.common.add_alternative_title(titles.native.value_or(""), "native");
        if (media.synonyms) {
            for (const auto& name : *media.synonyms) {
                if (name) {
                    info.common.add_alternative_title(*name);
                }
            }
        }
	}

	template<class Info>
	void set_cover(Info& info, const dto::MediaPreview& media, std::string_view preferred_size) {
        if (!media.coverImage) {
            return;
        }
        const auto& cover = *media.coverImage;
        Image image;
        const auto* preferred = preferred_size == "large" ? &cover.large : &cover.extraLarge;
        for (const auto* size : {preferred, &cover.extraLarge, &cover.large, &cover.medium}) {
            if (!*size || (*size)->empty() || std::ranges::any_of(image.variants,
                    [&](const ImageVariant& value) { return value.url == **size; })) {
                continue;
            }
            // AniList supplies size labels, not exact pixel dimensions.
            image.variants.push_back({.url = **size});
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

std::string graphql_body(std::string_view query, boost::json::object variables) {
	boost::json::object body;
	body["query"]     = boost::json::string(query);
	body["variables"] = std::move(variables);
	return boost::json::serialize(body);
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

std::string display_title(const dto::MediaPreview& media) {
    for (const auto* title : {&media.title.english, &media.title.romaji, &media.title.native}) {
        if (*title && !(*title)->empty()) {
            return **title;
        }
    }
    return {};
}

namespace {
template<class Info>
Info make_preview(const dto::MediaPreview& media) {
	Info info;
	if (const auto id = media.id; id > 0) {
		info.id = std::to_string(id);
	}
	info.common.title = display_title(media);
	set_titles(info, media);
	set_external_ids(info, media);
	set_cover(info, media, "large");
	return info;
}

template<class Info>
Info make_info(const dto::Media& media) {
	Info info;
	if (const auto id = media.id; id > 0) {
		info.id = std::to_string(id);
	}
	info.common.title = display_title(media);
	set_titles(info, media);
	set_external_ids(info, media);

	if (media.description && !media.description->empty()) {
		info.common.description = text::from_html(*media.description);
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
    if (media.genres) {
        for (const auto& genre : *media.genres) {
            if (genre && !genre->empty()) {
                info.common.tags.push_back(Tag{.name = *genre, .ref = *genre});
            }
        }
    }
    if (media.tags) {
        for (const auto& tag : *media.tags) {
            if (tag && !tag->name.empty()) {
                info.common.tags.push_back(Tag{.name = tag->name});
            }
        }
    }

    if constexpr (std::is_same_v<Info, MangaInfo>) {
        if (media.staff) {
            for (const auto& edge : media.staff->edges) {
                if (!edge || edge->node.name.full.empty()) {
                    continue;
                }
                const auto& name = edge->node.name.full;
                // First credit wins; a Story & Art credit fills both roles.
                if (edge->role.find("Story") != std::string::npos && info.author.name.empty()) {
                    info.author = RelatedUser{.name = name};
                }
                if (edge->role.find("Art") != std::string::npos && info.artist.name.empty()) {
                    info.artist = RelatedUser{.name = name};
                }
            }
        }
    }

	// averageScore is a 0-100 mean.
	constexpr int score_max = 100;
	if (const auto& score = media.averageScore; score && *score >= 0 && *score <= score_max) {
		info.common.rating = Rating::from_score(*score, score_max);
	}

	info.common.status = map_status(media.status.value_or(""));
	info.common.release_time = release_date(media.startDate);

	if constexpr (std::is_same_v<Info, MangaInfo>) {
		if (const auto& chapters = media.chapters; chapters && *chapters >= 0) {
			info.total_chapters = *chapters;
		}
	}

	info.common.is_hentai = media.isAdult.value_or(false);
	return info;
}

} // namespace

MangaInfo media_to_preview(const dto::MediaPreview& media) { return make_preview<MangaInfo>(media); }
MangaInfo media_to_info(const dto::Media& media) { return make_info<MangaInfo>(media); }
AnimeInfo anime_to_preview(const dto::MediaPreview& media) { return make_preview<AnimeInfo>(media); }
AnimeInfo anime_to_info(const dto::Media& media) {
    auto info = make_info<AnimeInfo>(media);
    if (const auto& count = media.episodes; count && *count >= 0) {
        info.total_episodes = *count;
    }
    if (auto minutes = media.duration.value_or(0); minutes > 0)
        info.episode_duration = std::chrono::minutes(minutes);
    const auto year = media.seasonYear.value_or(0);
    if (year > 0 && year <= int(std::chrono::year::max())) info.year = std::chrono::year(static_cast<int>(year));
    const auto season = media.season.value_or("");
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
