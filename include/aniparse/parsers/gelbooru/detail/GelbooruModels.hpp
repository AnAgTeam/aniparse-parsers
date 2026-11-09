#pragma once
#include <optional>
#include <cstdint>
#include <utility>
#include <aniparse/json/Conversion.hpp>
#include <boost/describe.hpp>
#include <string>
#include <vector>

namespace aniparse::parsers::gelbooru::dto {
struct Post {
	std::int64_t id;
	Tolerant<std::string> file_url;
	Tolerant<std::string> preview_url;
	Tolerant<std::string> sample_url;
	Tolerant<std::string> tags;
	Tolerant<std::string> owner;
	Tolerant<std::string> rating;
	Tolerant<int> width;
	Tolerant<int> height;
	Tolerant<std::int64_t> change;
};
BOOST_DESCRIBE_STRUCT(Post, (), (id, file_url, preview_url, sample_url, tags, owner, rating, width, height, change))
// DAPI uses an absent/null post member or an empty string for zero results.
// Other strings and malformed arrays remain conversion errors.
struct PostList {
	std::vector<Post> items;
};
template <class Context, class FullContext>
boost::system::result<PostList> tag_invoke(boost::json::try_value_to_tag<PostList>,
                                           const boost::json::value& input, const Context&, const FullContext& context) {
	if (const auto* text = input.if_string(); text && text->empty())
		return PostList{};
	auto posts = boost::json::try_value_to<std::vector<Post>>(input, context);
	if (!posts)
		return {boost::system::in_place_error, posts.error()};
	return PostList{std::move(*posts)};
}
struct Page {
	std::optional<PostList> post;
};
BOOST_DESCRIBE_STRUCT(Page, (), (post))
struct Suggestion {
	std::string value;
	Tolerant<std::string> label;
	Tolerant<std::string> post_count;
	Tolerant<std::string> category;
};
BOOST_DESCRIBE_STRUCT(Suggestion, (), (value, label, post_count, category))
} // namespace aniparse::parsers::gelbooru::dto
