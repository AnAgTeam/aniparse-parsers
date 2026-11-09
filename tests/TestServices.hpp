#pragma once
#include <aniparse/runtime/RuntimeServices.hpp>
#include <aniparse/net/CookieStore.hpp>

inline std::shared_ptr<aniparse::RuntimeServices> test_services(
    std::shared_ptr<aniparse::HttpClient> client,
    std::shared_ptr<aniparse::Logger> logger = nullptr) {
    auto services = std::make_shared<aniparse::RuntimeServices>();
    services->client = std::move(client);
    services->logger = std::move(logger);
    return services;
}

namespace test_services_detail {
class Client final : public aniparse::HttpClient {
public:
    aniparse::RequestTask<aniparse::HttpResponse> do_request(aniparse::ConfiguredGetRequest) override { co_return aniparse::HttpResponse{}; }
    aniparse::RequestTask<aniparse::HttpResponse> do_request(aniparse::ConfiguredPostRequest) override { co_return aniparse::HttpResponse{}; }
    aniparse::RequestTask<aniparse::HttpResponse> do_request(aniparse::ConfiguredPostMultipartRequest) override { co_return aniparse::HttpResponse{}; }
    void apply_client_config(aniparse::HttpClientConfig) override {}
    std::shared_ptr<aniparse::CookieJar> make_cookie_jar() override { return std::make_shared<aniparse::MemoryCookieJar>(); }
};
}
inline auto test_services() { return test_services(std::make_shared<test_services_detail::Client>()); }
