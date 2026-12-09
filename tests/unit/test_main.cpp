#include "ferf/channel_catalog.h"
#include "ferf/retarget.h"
#include "ferf/version.h"

#include <array>
#include <cmath>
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
    FERF_CHECK(ferf::PackRuntimeVersion(1, 10, 163) == 0x010A0A30);
    FERF_CHECK(ferf::PackRuntimeVersion(1, 11, 240) == 0x010B0F00);
    FERF_CHECK(ferf::kOgRuntimeVersion == 0x010A0A30);
    FERF_CHECK(ferf::kAeRuntimeVersion == 0x010B0F00);

    const auto catalog = ferf::GetChannelCatalog();
    FERF_CHECK(catalog.size() == ferf::kNativeChannelCount);
    FERF_CHECK(catalog[0].canonicalName == "BrowSqueeze");
    FERF_CHECK(catalog[2].canonicalName == "JawOpen");
    FERF_CHECK(catalog[52].canonicalName == "LookLeft");
    FERF_CHECK(catalog[53].canonicalName == "LookRight");
    for (std::uint32_t index = 0; index < catalog.size(); ++index) {
        FERF_CHECK(catalog[index].index == index);
        FERF_CHECK(ferf::FindChannel(catalog[index].canonicalName) == &catalog[index]);
        FERF_CHECK(ferf::FindChannel(index) == &catalog[index]);
    }
    FERF_CHECK(ferf::FindChannel("JawOpen") == &catalog[2]);
    FERF_CHECK(ferf::FindChannel("NotAChannel") == nullptr);
    FERF_CHECK(ferf::FindChannel(54) == nullptr);

    std::array<float, ferf::kNativeChannelCount> source{};
    source[2] = 0.5F;
    std::array<ferf::Contribution, 8> output{};

    ferf::Graph graph;
    FERF_CHECK(graph.AddMapping(ferf::Mapping{
        .sourceChannel = 2,
        .targetMorph = "Custom_Mouth_Open",
        .scale = 1.0F,
    }));
    FERF_CHECK(graph.AddMapping(ferf::Mapping{
        .sourceChannel = 2,
        .targetMorph = "Custom_Cheek_Stretch",
        .scale = 0.35F,
    }));
    auto count = graph.Evaluate(source, output);
    FERF_CHECK(count == 2);
    FERF_CHECK(output[0].targetMorph == "Custom_Mouth_Open");
    FERF_CHECK(std::fabs(output[0].weight - 0.5F) < 1e-6F);
    FERF_CHECK(output[1].targetMorph == "Custom_Cheek_Stretch");
    FERF_CHECK(std::fabs(output[1].weight - 0.175F) < 1e-6F);

    source[2] = 0.0F;
    source[17] = 1.0F;
    source[40] = 1.0F;
    graph.Clear();
    FERF_CHECK(graph.AddMapping(ferf::Mapping{
        .sourceChannel = 17,
        .targetMorph = "Custom_Mouth_Joy",
        .scale = 0.8F,
    }));
    FERF_CHECK(graph.AddMapping(ferf::Mapping{
        .sourceChannel = 40,
        .targetMorph = "Custom_Mouth_Joy",
        .scale = 0.8F,
    }));
    count = graph.Evaluate(source, output);
    FERF_CHECK(count == 1);
    FERF_CHECK(std::fabs(output[0].weight - 1.6F) < 1e-6F);

    ferf::Mapping inverted{
        .sourceChannel = 2,
        .targetMorph = "Inverted",
        .invert = true,
    };
    FERF_CHECK(std::fabs(ferf::ApplyResponse(0.25F, inverted) - 0.75F) < 1e-6F);

    ferf::Mapping curved{
        .sourceChannel = 2,
        .targetMorph = "Curved",
        .curve = ferf::ResponseCurve::Smoothstep,
    };
    FERF_CHECK(std::fabs(ferf::ApplyResponse(0.5F, curved) - 0.5F) < 1e-6F);
    FERF_CHECK(ferf::ApplyResponse(0.25F, curved) < 0.25F);

    ferf::Mapping thresholded{
        .sourceChannel = 2,
        .targetMorph = "Thresholded",
        .threshold = 0.4F,
    };
    FERF_CHECK(ferf::ApplyResponse(0.4F, thresholded) == 0.0F);
    FERF_CHECK(std::fabs(ferf::ApplyResponse(0.7F, thresholded) - 0.5F) < 1e-6F);

    FERF_CHECK(!graph.AddMapping(ferf::Mapping{ .sourceChannel = 54, .targetMorph = "Bad" }));
    FERF_CHECK(!graph.AddMapping(ferf::Mapping{ .sourceChannel = 0, .targetMorph = "" }));
    FERF_CHECK(!graph.AddMapping(ferf::Mapping{
        .sourceChannel = 0,
        .targetMorph = "BadClamp",
        .clampMin = 1.0F,
        .clampMax = 0.0F,
    }));

    if (g_failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", g_failures);
        return 1;
    }

    std::puts("ferf_tests: all checks passed");
    return 0;
}
