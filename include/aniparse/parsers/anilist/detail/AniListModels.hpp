#pragma once

#include <aniparse/json/Conversion.hpp>
#include <boost/describe.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace aniparse::parsers::anilist::dto {

// Wire models contain only fields this parser consumes. Member names match the
// GraphQL response; shared MangaInfo/AnimeInfo models remain JSON-independent.
struct Titles {
    std::optional<std::string> romaji;
    std::optional<std::string> english;
    std::optional<std::string> native;
};
BOOST_DESCRIBE_STRUCT(Titles, (), (romaji, english, native))

struct CoverImage {
    std::optional<std::string> extraLarge;
    std::optional<std::string> large;
    std::optional<std::string> medium;
};
BOOST_DESCRIBE_STRUCT(CoverImage, (), (extraLarge, large, medium))

struct MediaPreview {
    std::int64_t id = 0;
    Titles title;
    Tolerant<std::int64_t> idMal;
    Tolerant<std::vector<Tolerant<std::string>>> synonyms;
    Tolerant<CoverImage> coverImage;
};
BOOST_DESCRIBE_STRUCT(MediaPreview, (), (id, title, idMal, synonyms, coverImage))

struct MediaCard : MediaPreview {
    std::string type;
};
BOOST_DESCRIBE_STRUCT(MediaCard, (MediaPreview), (type))

struct Tag {
    std::string name;
};
BOOST_DESCRIBE_STRUCT(Tag, (), (name))

struct StaffName {
    std::string full;
};
BOOST_DESCRIBE_STRUCT(StaffName, (), (full))

struct StaffNode {
    StaffName name;
};
BOOST_DESCRIBE_STRUCT(StaffNode, (), (name))

struct StaffEdge {
    std::string role;
    StaffNode node;
};
BOOST_DESCRIBE_STRUCT(StaffEdge, (), (role, node))

struct Staff {
    // One malformed credit must not erase the remaining authors/artists.
    std::vector<Tolerant<StaffEdge>> edges;
};
BOOST_DESCRIBE_STRUCT(Staff, (), (edges))

struct FuzzyDate {
    std::optional<int> year;
    std::optional<int> month;
    std::optional<int> day;
};
BOOST_DESCRIBE_STRUCT(FuzzyDate, (), (year, month, day))

struct Media : MediaPreview {
    Tolerant<std::string> description;
    Tolerant<std::vector<Tolerant<std::string>>> genres;
    Tolerant<std::vector<Tolerant<Tag>>> tags;
    Tolerant<Staff> staff;
    Tolerant<int> averageScore;
    Tolerant<std::string> status;
    Tolerant<FuzzyDate> startDate;
    Tolerant<std::int64_t> chapters;
    Tolerant<std::int64_t> episodes;
    Tolerant<std::int64_t> duration;
    Tolerant<std::string> season;
    Tolerant<int> seasonYear;
    Tolerant<bool> isAdult;
};
BOOST_DESCRIBE_STRUCT(Media, (MediaPreview),
    (description, genres, tags, staff, averageScore, status, startDate, chapters,
     episodes, duration, season, seasonYear, isAdult))

struct PageInfo {
    // An unknown total is allowed, a malformed/negative total is not.
    std::optional<std::size_t> total;
    std::optional<bool> hasNextPage;
};
BOOST_DESCRIBE_STRUCT(PageInfo, (), (total, hasNextPage))

struct MediaPage {
    std::vector<MediaCard> media;
    std::optional<PageInfo> pageInfo;
};
BOOST_DESCRIBE_STRUCT(MediaPage, (), (media, pageInfo))

struct PageData {
    MediaPage Page;
};
BOOST_DESCRIBE_STRUCT(PageData, (), (Page))

struct GenreData {
    std::vector<std::string> GenreCollection;
};
BOOST_DESCRIBE_STRUCT(GenreData, (), (GenreCollection))

struct RelationEdge {
    std::string relationType;
    MediaCard node;
};
BOOST_DESCRIBE_STRUCT(RelationEdge, (), (relationType, node))

struct Relations {
    std::vector<RelationEdge> edges;
};
BOOST_DESCRIBE_STRUCT(Relations, (), (edges))

struct RelatedMedia {
    Relations relations;
};
BOOST_DESCRIBE_STRUCT(RelatedMedia, (), (relations))

template<class T>
struct MediaData {
    std::optional<T> Media;
    BOOST_DESCRIBE_CLASS(MediaData, (), (Media), (), ())
};

struct GraphQLError {
    std::string message;
};
BOOST_DESCRIBE_STRUCT(GraphQLError, (), (message))

struct Errors {
    std::optional<std::vector<GraphQLError>> errors;
};
BOOST_DESCRIBE_STRUCT(Errors, (), (errors))

template<class T>
struct Response {
    T data;
    BOOST_DESCRIBE_CLASS(Response, (), (data), (), ())
};

} // namespace aniparse::parsers::anilist::dto
