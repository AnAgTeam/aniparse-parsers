#pragma once
#include <cstdint>
#include <aniparse/json/Conversion.hpp>
#include <boost/describe.hpp>
#include <string>
#include <vector>

namespace aniparse::parsers::danbooru::dto {
struct Variant {
	std::string type;
	Tolerant<std::string> url;
};
BOOST_DESCRIBE_STRUCT(Variant, (), (type, url))
struct Asset {
	Tolerant<std::vector<Tolerant<Variant>>> variants;
};
BOOST_DESCRIBE_STRUCT(Asset, (), (variants))
struct Post {
	std::int64_t id;
	Tolerant<std::string> file_ext;
	Tolerant<std::string> file_url;
	Tolerant<std::string> preview_file_url;
	Tolerant<std::string> updated_at;
	Tolerant<std::string> rating;
	Tolerant<std::string> tag_string_artist;
	Tolerant<std::string> tag_string_copyright;
	Tolerant<std::string> tag_string_character;
	Tolerant<std::string> tag_string_general;
	Tolerant<std::string> tag_string_meta;
	Tolerant<int> image_width;
	Tolerant<int> image_height;
	Tolerant<Asset> media_asset;
};
BOOST_DESCRIBE_STRUCT(Post, (), (id, file_ext, file_url, preview_file_url, updated_at, rating, tag_string_artist, tag_string_copyright, tag_string_character, tag_string_general, tag_string_meta, image_width, image_height, media_asset))
struct Suggestion {
	std::string value;
	Tolerant<std::string> label;
	Tolerant<std::int64_t> post_count;
	Tolerant<int> category;
};
BOOST_DESCRIBE_STRUCT(Suggestion, (), (value, label, post_count, category))
struct Pool {
	std::int64_t id;
	Tolerant<std::string> name, description, updated_at;
	std::size_t post_count;
};
BOOST_DESCRIBE_STRUCT(Pool, (), (id, name, description, updated_at, post_count))
} // namespace aniparse::parsers::danbooru::dto
