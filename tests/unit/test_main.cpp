#include "ferf/version.h"

#include <cstdio>
#include <string_view>

namespace
{
    int g_failures = 0;

    void Check(bool a_condition, std::string_view a_expression, int a_line)
    {
        if (!a_condition) {
            std::fprintf(stderr, "FAIL line %d: %.*s\n", a_line, static_cast<int>(a_expression.size()), a_expression.data());
            ++g_failures;
        }
    }
}

#define FERF_CHECK(expression) Check((expression), #expression, __LINE__)

int main()
{
    FERF_CHECK(ferf::kPluginName == "FERF");
    FERF_CHECK(ferf::kStage == "FERF-01");
    FERF_CHECK(ferf::kOgRuntimeVersion == 0x010A0A30);
    FERF_CHECK(ferf::kAeRuntimeVersion == 0x01110F00);

    if (g_failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", g_failures);
        return 1;
    }

    std::puts("ferf_tests: all checks passed");
    return 0;
}
