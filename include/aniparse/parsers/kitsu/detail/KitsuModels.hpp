#pragma once
#include <optional>
#include <utility>
#include <aniparse/json/Conversion.hpp>
#include <boost/describe.hpp>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace aniparse::parsers::kitsu::dto {
struct Size {
	Tolerant<int> width, height;
};
BOOST_DESCRIBE_STRUCT(Size, (), (width, height))
struct PosterMeta {
	Tolerant<std::map<std::string, Tolerant<Size>>> dimensions;
};
BOOST_DESCRIBE_STRUCT(PosterMeta, (), (dimensions))
struct Poster {
	Tolerant<std::string> original, large, medium, small, tiny;
	Tolerant<PosterMeta> meta;
};
BOOST_DESCRIBE_STRUCT(Poster, (), (original, large, medium, small, tiny, meta))
struct Attributes {
	Tolerant<std::string> canonicalTitle, synopsis, averageRating, status, startDate, ageRating;
	Tolerant<std::map<std::string, Tolerant<std::string>>> titles;
	Tolerant<std::vector<Tolerant<std::string>>> abbreviatedTitles;
	Tolerant<Poster> posterImage;
	Tolerant<int> chapterCount, episodeCount, episodeLength;
	Tolerant<std::string> title, externalSite, externalId;
};
BOOST_DESCRIBE_STRUCT(Attributes, (), (canonicalTitle, synopsis, averageRating, status, startDate, ageRating, titles, abbreviatedTitles, posterImage, chapterCount, episodeCount, episodeLength, title, externalSite, externalId))
struct Resource {
	std::string id;
	std::optional<std::string> type;
	Tolerant<Attributes> attributes;
};
BOOST_DESCRIBE_STRUCT(Resource, (), (id, type, attributes))
struct Meta {
	std::optional<std::size_t> count;
};
BOOST_DESCRIBE_STRUCT(Meta, (), (count))
template <class T>
struct Response {
	T data;
	Tolerant<std::vector<Tolerant<Resource>>> included;
	std::optional<Meta> meta;
	std::span<const Tolerant<Resource>> included_resources() const {
		return included ? std::span<const Tolerant<Resource>>(*included) : std::span<const Tolerant<Resource>>{};
	}
	BOOST_DESCRIBE_CLASS(Response, (), (data, included, meta), (), ())
};

// ID and slug endpoints return a resource and a collection respectively.
// Select the actual shape before conversion so diagnostics keep nested paths.
struct MediaSelection {
	std::optional<Resource> item;
};
template <class Context, class FullContext>
boost::system::result<MediaSelection> tag_invoke(boost::json::try_value_to_tag<MediaSelection>,
                                                 const boost::json::value& input, const Context&, const FullContext& context) {
	if (input.is_null())
		return MediaSelection{};
	if (input.is_array()) {
		auto items = boost::json::try_value_to<std::vector<Resource>>(input, context);
		if (!items)
			return {boost::system::in_place_error, items.error()};
		if (items->empty())
			return MediaSelection{};
		return MediaSelection{std::move(items->front())};
	}
	auto item = boost::json::try_value_to<Resource>(input, context);
	if (!item)
		return {boost::system::in_place_error, item.error()};
	return MediaSelection{std::move(*item)};
}
using Detail = Response<MediaSelection>;
using Page   = Response<std::vector<Resource>>;
struct MappedPage {
	std::optional<std::vector<Resource>> included;
};
BOOST_DESCRIBE_STRUCT(MappedPage, (), (included))
struct Identity {
	std::string type, id;
};
BOOST_DESCRIBE_STRUCT(Identity, (), (type, id))
struct Destination {
	std::optional<Identity> data;
};
BOOST_DESCRIBE_STRUCT(Destination, (), (data))
struct Relationships {
	std::optional<Destination> destination;
};
BOOST_DESCRIBE_STRUCT(Relationships, (), (destination))
struct RelationAttributes {
	Tolerant<std::string> role;
};
BOOST_DESCRIBE_STRUCT(RelationAttributes, (), (role))
struct Relation {
	Relationships relationships;
	Tolerant<RelationAttributes> attributes;
};
BOOST_DESCRIBE_STRUCT(Relation, (), (relationships, attributes))
using Relations = Response<std::vector<Relation>>;
} // namespace aniparse::parsers::kitsu::dto
