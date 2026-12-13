#include "ferf/channel_catalog.h"
#include "ferf/morph_binding.h"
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

bool TestExpressionProfile();
bool TestDiagnosticRing();
bool TestObserverAbi();
bool TestTraceAndPatch();
bool TestWin32HookInstaller();

bool ReplayShadowInputs();
bool ExportTraceFixtures(const char* path);
bool TestTriResourceAndExecutor();

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--replay-shadow") {
        return ReplayShadowInputs() ? 0 : 1;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--export-trace-fixtures") {
        return ExportTraceFixtures(argv[2]) ? 0 : 1;
    }
    FERF_CHECK(TestExpressionProfile());
    FERF_CHECK(TestDiagnosticRing());
    FERF_CHECK(TestObserverAbi());
    FERF_CHECK(TestTraceAndPatch());
    FERF_CHECK(TestWin32HookInstaller());
    FERF_CHECK(TestTriResourceAndExecutor());
    FERF_CHECK(ferf::kPluginName == "FERF");
    FERF_CHECK(ferf::kStage == "FERF-03C");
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

    ferf::MorphCatalog morphCatalog;
    FERF_CHECK(morphCatalog.Add(ferf::MorphRecordView{
        .name = "FERF_Test_Mouth_Open",
        .layout = ferf::RecordLayout::Primary,
        .type = ferf::RecordType::Diff,
        .ordinal = 300,
        .packedVertexCount = 8,
        .modelVertexCount = 12,
        .recordAddress = 0x70001000,
        .hasData = true,
    }) == ferf::BindingError::None);
    FERF_CHECK(morphCatalog.Add(ferf::MorphRecordView{
        .name = "JournalHigh",
        .layout = ferf::RecordLayout::Primary,
        .type = ferf::RecordType::Diff,
        .ordinal = 271,
        .packedVertexCount = 4,
        .modelVertexCount = 12,
        .recordAddress = 0x70002000,
        .hasData = true,
    }) == ferf::BindingError::None);
    FERF_CHECK(morphCatalog.Add(ferf::MorphRecordView{
        .name = "JournalHigh",
        .packedVertexCount = 4,
        .modelVertexCount = 12,
        .recordAddress = 0x70002038,
        .hasData = true,
    }) == ferf::BindingError::DuplicateName);
    FERF_CHECK(morphCatalog.Add(ferf::MorphRecordView{
        .name = "SecondaryStat",
        .layout = ferf::RecordLayout::Secondary,
        .type = ferf::RecordType::Stat,
        .recordAddress = 0x70003000,
        .hasData = true,
    }) == ferf::BindingError::UnsupportedRecordType);
    FERF_CHECK(morphCatalog.Add({
        .name = "NativeJaw",
        .ordinal = 2,
        .packedVertexCount = 4,
        .modelVertexCount = 12,
        .recordAddress = 0x70004000,
        .hasData = true,
    }) == ferf::BindingError::None);
    FERF_CHECK(morphCatalog.Add({
        .name = "NativeSmile",
        .ordinal = 17,
        .packedVertexCount = 4,
        .modelVertexCount = 12,
        .recordAddress = 0x70005000,
        .hasData = true,
    }) == ferf::BindingError::None);
    FERF_CHECK(morphCatalog.Add({
        .name = "SecondaryDiff",
        .layout = ferf::RecordLayout::Secondary,
        .recordAddress = 0x70003000,
        .hasData = true,
    }) == ferf::BindingError::UnsupportedLayout);
    const ferf::ResourceKey resource{ 0x100, 0x200, 7 };
    const ferf::GeometryDomain domain{ 12, 0xABC };
    FERF_CHECK(morphCatalog.Bind(resource, domain) == ferf::BindingError::None);
    FERF_CHECK(morphCatalog.Add({}) == ferf::BindingError::AlreadyBound);
    FERF_CHECK(morphCatalog.IsBound());
    FERF_CHECK(morphCatalog.Find("FERF_Test_Mouth_Open") != nullptr);
    FERF_CHECK(morphCatalog.Find("FERF_Test_Mouth_Open")->ordinal == 300);

    std::array<ferf::NativeContribution, 2> nativeContributions{ {
        { 0x70004000, 0.5F, 2, 2 },
        { 0x70005000, 0.25F, 17, 17 },
    } };
    std::array<ferf::Contribution, 2> proxyContributions{ {
        { "FERF_Test_Mouth_Open", 0.75F },
        { "JournalHigh", 0.5F },
    } };
    std::array<ferf::PlannedRecord, 8> planOutput{};

    ferf::BatchPlanner planner;
    auto planError = planner.Build(
        morphCatalog,
        resource, domain,
        ferf::PlanMode::Additive,
        {},
        nativeContributions,
        proxyContributions,
        planOutput);
    FERF_CHECK(planError == ferf::PlanError::None);
    FERF_CHECK(planner.LastPlan().size() == 4);

    std::array<bool, ferf::kNativeChannelCount> replaced{};
    replaced[2] = true;
    planError = planner.Build(
        morphCatalog,
        resource, domain,
        ferf::PlanMode::ReplaceMapped,
        replaced,
        nativeContributions,
        proxyContributions,
        planOutput);
    FERF_CHECK(planError == ferf::PlanError::None);
    FERF_CHECK(planner.LastPlan().size() == 3);
    FERF_CHECK(planner.LastPlan()[0].recordAddress == 0x70005000);

    proxyContributions[0] = ferf::Contribution{ "Missing", 0.5F };
    planError = planner.Build(
        morphCatalog,
        resource, domain,
        ferf::PlanMode::Additive,
        {},
        nativeContributions,
        proxyContributions,
        planOutput);
    FERF_CHECK(planError == ferf::PlanError::UnknownTarget);
    FERF_CHECK(planner.LastPlan().empty());
    FERF_CHECK(planOutput[0].recordAddress == 0x70005000);

    std::array<ferf::PlannedRecord, 2> tooSmall{};
    proxyContributions[0] = ferf::Contribution{ "FERF_Test_Mouth_Open", 0.5F };
    planError = planner.Build(
        morphCatalog,
        resource, domain,
        ferf::PlanMode::Additive,
        {},
        nativeContributions,
        proxyContributions,
        tooSmall);
    FERF_CHECK(planError == ferf::PlanError::CapacityExceeded);
    FERF_CHECK(planner.LastPlan().empty());
    FERF_CHECK(tooSmall[0].recordAddress == 0);

    FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
        {}, {}, proxyContributions, planOutput) == ferf::PlanError::None);
    FERF_CHECK(planner.LastPlan().size() == 2);
    FERF_CHECK(planner.LastPlan()[0].recordAddress == 0x70001000);

    ferf::Graph mouthOpen;
    FERF_CHECK(mouthOpen.AddMapping({.sourceChannel = 2, .targetMorph = "FERF_Test_Mouth_Open"}));
    std::array<float, ferf::kNativeChannelCount> playback{};
    for (const float jawOpen : {0.75F, 0.25F, 0.0F}) {
        playback[2] = jawOpen;
        const auto proxyCount = mouthOpen.Evaluate(playback, output);
        FERF_CHECK(proxyCount == (jawOpen == 0.0F ? 0u : 1u));
        const auto proxy = std::span(output).first(proxyCount);
        FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
            {}, nativeContributions, proxy, planOutput) == ferf::PlanError::None);
        const auto plan = planner.LastPlan();
        FERF_CHECK(plan.size() == nativeContributions.size() + proxyCount);
        FERF_CHECK(plan[0].recordAddress == nativeContributions[0].recordAddress &&
            plan[0].weight == nativeContributions[0].weight &&
            plan[1].recordAddress == nativeContributions[1].recordAddress &&
            plan[1].weight == nativeContributions[1].weight);
        if (!proxy.empty()) {
            FERF_CHECK(plan.back().proxy && plan.back().recordAddress == 0x70001000 &&
                plan.back().weight == jawOpen);
        }
        FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
            {}, {}, proxy, planOutput) == ferf::PlanError::None);
        FERF_CHECK(planner.LastPlan().size() == proxyCount);
    }

    auto stale = resource;
    ++stale.generation;
    FERF_CHECK(planner.Build(morphCatalog, stale, domain, ferf::PlanMode::Additive,
        {}, {}, proxyContributions, planOutput) == ferf::PlanError::WrongResource);
    FERF_CHECK(planner.LastPlan().empty());
    FERF_CHECK(planner.Build(morphCatalog, resource, {12, 0xDEF}, ferf::PlanMode::Additive,
        {}, {}, proxyContributions, planOutput) == ferf::PlanError::VertexDomainMismatch);

    nativeContributions[1] = nativeContributions[0];
    nativeContributions[1].weight = 0.75F;
    FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
        {}, nativeContributions, {}, planOutput) == ferf::PlanError::None);
    FERF_CHECK(planner.LastPlan().size() == 2);
    FERF_CHECK(planOutput[0].weight == 0.5F && planOutput[1].weight == 0.75F);
    nativeContributions[1].auxiliary = 0x80000000;
    FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
        {}, nativeContributions, {}, planOutput) == ferf::PlanError::UnsupportedAuxiliary);
    nativeContributions[1].auxiliary = 0;
    ++nativeContributions[1].ordinal;
    FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
        {}, nativeContributions, {}, planOutput) == ferf::PlanError::InvalidNativeRecord);

    proxyContributions[1] = proxyContributions[0];
    proxyContributions[1].weight = 0.75F;
    FERF_CHECK(planner.Build(morphCatalog, resource, domain, ferf::PlanMode::Additive,
        {}, {}, proxyContributions, planOutput) == ferf::PlanError::WeightOverflow);
    FERF_CHECK(planner.LastPlan().empty());
    FERF_CHECK(morphCatalog.Bind(stale, domain) == ferf::BindingError::AlreadyBound);
    FERF_CHECK(!morphCatalog.IsBound() && morphCatalog.Records().empty());

    if (g_failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", g_failures);
        return 1;
    }

    std::puts("ferf_tests: all checks passed");
    return 0;
}
