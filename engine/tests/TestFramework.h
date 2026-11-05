/**
 * @file TestFramework.h
 * @brief Dependency-free micro test framework (registration + CHECK macros).
 */
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace hk::test {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

}  // namespace hk::test

#define HK_CONCAT_INNER(a, b) a##b
#define HK_CONCAT(a, b) HK_CONCAT_INNER(a, b)

/** Defines and registers a test case. */
#define TEST_CASE(name)                                                                    \
    static void HK_CONCAT(test_fn_, __LINE__)();                                           \
    static hk::test::Registrar HK_CONCAT(test_reg_, __LINE__)(name, HK_CONCAT(test_fn_, __LINE__)); \
    static void HK_CONCAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
            ++hk::test::failures();                                                       \
        }                                                                                 \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                                             \
    do {                                                                                  \
        const double va_ = (a), vb_ = (b);                                                \
        if (!(std::abs(va_ - vb_) <= (tol))) {                                            \
            std::printf("    FAILED %s:%d: %s = %g, expected %g (tol %g)\n", __FILE__, __LINE__, #a, va_, vb_, \
                        static_cast<double>(tol));                                        \
            ++hk::test::failures();                                                       \
        }                                                                                 \
    } while (0)
