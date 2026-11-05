/**
 * @file main.cpp
 * @brief Test runner: executes every registered TEST_CASE and reports failures.
 */
#include <cstring>

#include "TestFramework.h"

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const auto& t : hk::test::registry()) {
        if (filter && std::strstr(t.name, filter) == nullptr) continue;
        const int before = hk::test::failures();
        t.fn();
        ++run;
        std::printf("%s %s\n", hk::test::failures() == before ? "[ ok ]" : "[FAIL]", t.name);
    }
    std::printf("\n%d tests, %d failed checks\n", run, hk::test::failures());
    return hk::test::failures() == 0 ? 0 : 1;
}
