/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include "CoroTest.hpp"

#include <cstdlib>
#include <string_view>

namespace aniparse::test {

// Missing, empty and "0" disable network access; all other values enable it.
inline bool live_enabled() {
    const char* value = std::getenv("ANIPARSE_TEST_LIVE");
    return value && *value && std::string_view(value) != "0";
}

} // namespace aniparse::test

// Gate before creating the coroutine: disabled tests construct no transport and
// perform no network work. The normal fixture tests run independently of this flag.
#define LIVE_CORO_TEST_CASE_IMPL(function, title, tags) \
    static coro::task<void> function(); \
    TEST_CASE(title, tags "[network]") { \
        if (!aniparse::test::live_enabled()) { \
            SKIP("Set ANIPARSE_TEST_LIVE=1 to enable network checks"); \
        } \
        coro::sync_wait(function()); \
    } \
    static coro::task<void> function()

#define LIVE_CORO_TEST_CASE(title, tags) \
    LIVE_CORO_TEST_CASE_IMPL(CORO_TEST_TEST_UNIQUE_NAME, title, tags)
