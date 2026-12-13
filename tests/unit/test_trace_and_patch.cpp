#include "ferf/diagnostic_capture.h"
#include "ferf/native_snapshot.h"
#include "ferf/retarget_manifest.h"
#include "ferf/patch_transaction.h"

#include <sstream>
#include <fstream>
#include <string>
#include <thread>
#include <latch>

namespace
{
    struct SyntheticCall
    {
        std::array<unsigned char, 5> bytes{0xe8, 1, 0, 0, 0};
        bool allocate = true;
        bool targetChanged = false;
        bool writeSucceeds = true;
        bool restoreSucceeds = true;

        bool Prepare() const { return allocate && bytes[0] == 0xe8 && bytes[1] == 1; }
        bool WriteAndVerify()
        {
            if (targetChanged) {
                return false;
            }
            bytes[1] = 2;
            return writeSucceeds;
        }
        bool RestoreAndVerify()
        {
            if (restoreSucceeds) {
                bytes[1] = 1;
            }
            return restoreSucceeds;
        }
    };
}

bool TestTraceAndPatch()
{
    using ferf::PatchResult;
    std::array<SyntheticCall, 2> sites{};
    const auto run = [&](bool quiet = true) {
        return ferf::InstallTransaction(std::span<SyntheticCall>(sites), quiet);
    };
    if (run(false) != PatchResult::Held || run() != PatchResult::Installed) {
        return false;
    }
    sites = {};
    sites[1].bytes[0] = 0x90;
    if (run() != PatchResult::PreflightFailed || sites[0].bytes[1] != 1) {
        return false;
    }
    sites = {};
    sites[1].allocate = false;
    if (run() != PatchResult::PreflightFailed || sites[0].bytes[1] != 1) {
        return false;
    }
    sites = {};
    sites[1].targetChanged = true;
    if (run() != PatchResult::RolledBack || sites[0].bytes[1] != 1) {
        return false;
    }
    sites = {};
    sites[1].writeSucceeds = false;
    if (run() != PatchResult::RolledBack || sites[0].bytes[1] != 1 || sites[1].bytes[1] != 1) {
        return false;
    }
    sites[1].restoreSucceeds = false;
    if (run() != PatchResult::Partial || sites[0].bytes[1] != 1 || sites[1].bytes[1] != 2) {
        return false;
    }

    using namespace ferf::diagnostics;
    static Capture capture;
    unsigned created = 0, forwarded = 0;
    capture.ObserveLazy([&] { ++created; return TraceEvent{}; }, [&] { ++forwarded; });
    if (created || forwarded != 1) return false;
    std::latch entered{1};
    std::latch finish{1};
    capture.Start();
    std::thread worker([&] {
        capture.Observe({.thread = 2, .site = Site::AnimationUpdate}, [&] {
            entered.count_down();
            finish.wait();
            capture.Observe({.thread = 2, .site = Site::HeadBatch}, [] {});
        });
    });
    entered.wait();
    capture.Stop();
    capture.Start();
    finish.count_down();
    worker.join();
    capture.Observe({.thread = 1, .site = Site::SingleDispatch}, [] {});
    capture.Stop();
    std::ostringstream output;
    Capture::Snapshot snapshot{};
    std::uint64_t epoch = 0;
    return capture.TryExport(output, snapshot, &epoch) &&
           snapshot.count == 2 && snapshot.dropped == 0 && epoch == 2;
}

bool ExportTraceFixtures(const char* path)
{
    using namespace ferf::diagnostics;
    static Capture capture;
    const auto exportWindow = [&](const std::string& filename) {
        capture.Stop();
        std::ofstream output(filename);
        Capture::Snapshot snapshot{};
        return capture.TryExport(output, snapshot);
    };
    {
        std::ofstream manifest(std::string(path) + ".manifest.json");
        manifest << "{\n  \"schema\": 3,\n";
        std::array<BatchWitness, 4> history{};
        auto& b = history[2];
        b.sequence = b.serial = b.resource = b.epoch = 1;
        b.route = b.status = 2;
        b.native = b.production = b.reference = 100;
        b.actual = b.expected = 200;
        b.present = 1ull << 41;
        WriteRetargetManifestTail(manifest, {.history = history, .configured = true, .assetValid = true,
            .shadowReady = true, .stableUpdates = 3, .lifecycleEpoch = 2, .observationSerial = 1,
            .builtShadowPlans = 9, .candidateShadowPlans = 7});
        if (!manifest) { return false; }
    }
    capture.Start();
    if (!exportWindow(std::string(path) + ".empty.csv")) {
        return false;
    }
    capture.Start();
    struct NativeStack
    {
        std::uint32_t indices[56] = {2, 17};
        float weights[54] = {0.5F, 0.25F};
    } native;
    const auto low = reinterpret_cast<std::uintptr_t>(&native);
    const auto high = low + sizeof(native);
    const auto snapshot = [&](TraceEvent& event) {
        CopyNativeSnapshot(event, native.indices, native.weights, low, high);
    };
    capture.Observe({.thread = 7, .site = Site::AnimationUpdate, .node = 12}, [&] {
        capture.Observe({.thread = 7, .site = Site::TargetUpdate, .shape = 99,
            .base = (std::uint64_t{20} << 32) | 77, .node = 12, .count = 20, .flag = 5}, [] {});
        for (int part = 0; part < 2; ++part) {
            // The deliberately reused shape token must not merge iterations.
            capture.Observe({.thread = 7, .site = Site::ResolveHeadPart, .shape = 42}, [&] {
                capture.Observe({.thread = 7, .site = Site::TargetPart, .shape = 42,
                    .morphData = 123, .base = 0x64616568, .node = 12, .count = 4, .flag = 6}, [] {});
            }, [](TraceEvent&) {}, [](TraceEvent& exit) { exit.morphData = 123; });
            capture.Observe({.thread = 7, .site = Site::ResetCall1, .shape = 42}, [&] {
                capture.Observe({.thread = 7, .site = Site::FeatureCommit, .geometry = 42}, [&] {
                    for (const auto site : {Site::BasisX, Site::BasisY, Site::BasisZ}) {
                        capture.Observe({.thread = 7, .site = site, .count = 4}, [] {},
                            [](TraceEvent&) {}, [](TraceEvent& exit) {
                                exit.flag = 1;
                                exit.shape = 0x3C00;
                                exit.geometry = 0x3C00;
                            });
                    }
                });
            });
            capture.Observe({.thread = 7, .site = Site::HeadBatch, .node = 12}, [&] {
                TraceEvent event{.thread = 7, .site = Site::BatchDispatch, .morphData = 123, .dispatchGeometry = 42,
                    .count = part == 0 ? 2u : 1u};
                capture.Observe(event, [&] {
                    capture.Observe({.thread = 7, .site = Site::GeometryEvaluator,
                        .shape = 1, .auxiliary = 90, .node = 2, .dispatchGeometry = 42, .count = 2, .flag = 1}, [&] {
                        capture.Observe({.thread = 7, .site = Site::RetargetDecode,
                            .shape = 42, .geometry = 7, .morphData = 123, .base = 1000,
                            .resourceArgument = 12, .dispatchGeometry = 42, .count = 4, .flag = 1}, [] {});
                        capture.Observe({.thread = 7, .site = Site::NumericFloat,
                            .geometry = 701, .morphData = 123, .base = 1001, .resourceArgument = part == 0 ? 0u : 1002u,
                            .auxiliary = 1001, .node = 12, .dispatchGeometry = 42, .count = 12, .flag = 1}, [] {});
                        capture.Observe({.thread = 7, .site = Site::NumericPacked,
                            .geometry = 702, .morphData = 123, .base = 2001, .resourceArgument = part == 0 ? 0u : 2002u,
                            .auxiliary = 2001, .node = 12, .dispatchGeometry = 42, .count = 12, .flag = 1}, [] {});
                    });
                    capture.Observe({.thread = 7, .site = Site::TopologyBuffer,
                        .shape = 500, .geometry = 600, .morphData = 123, .base = 700,
                        .resourceArgument = (std::uint64_t{24} << 32) | 24, .node = 4,
                        .dispatchGeometry = 42, .count = 4, .flag = 1}, [] {});
                    capture.Observe({.thread = 7, .site = Site::TopologyCompare,
                        .morphData = 123, .base = 55, .resourceArgument = 2, .auxiliary = 55,
                        .node = 0xFFFFFFFF, .dispatchGeometry = 42, .count = 4, .flag = 1}, [] {});
                    capture.Observe({.thread = 7, .site = Site::DeclaredHeadPart,
                        .shape = 500, .geometry = 600, .morphData = 123, .base = 7,
                        .resourceArgument = 99, .auxiliary = 2, .dispatchGeometry = 42, .count = 1, .flag = 1}, [] {});
                    for (unsigned phase = 1; phase <= 4; ++phase) {
                        capture.Observe({.thread = 7, .site = Site::ResourceChain,
                            .shape = 10, .geometry = 20, .morphData = 123, .base = 30,
                            .resourceArgument = 40, .auxiliary = 50, .node = 60,
                            .dispatchGeometry = 42, .count = 2, .flag = static_cast<std::uint8_t>((phase << 4) | 1)}, [] {});
                    }
                    capture.Observe({.thread = 7, .site = Site::LifetimeBinding,
                        .shape = 300, .geometry = 123, .morphData = 123, .base = 1,
                        .resourceArgument = 1, .auxiliary = 400, .node = 12,
                        .dispatchGeometry = 42, .count = 3, .flag = static_cast<std::uint8_t>(part == 0 ? 127 : 255)}, [] {});
                    capture.Observe({.thread = 7, .site = Site::NumericSummary,
                        .shape = part == 0 ? 0u : 2u, .geometry = 123, .morphData = 123, .base = 10,
                        .resourceArgument = 0x101, .auxiliary = std::uint64_t{1} << 32, .node = 12,
                        .dispatchGeometry = 42, .count = 12, .flag = static_cast<std::uint8_t>(part == 0 ? 129 : 131)}, [] {});
                    capture.Observe({.thread = 7, .site = Site::OwnedCommit,
                        .shape = part == 0 ? 0u : 7u, .geometry = 701, .morphData = 123,
                        .base = part == 0 ? 0u : 1002u, .resourceArgument = part == 0 ? 0u : 2002u,
                        .auxiliary = part == 0 ? 0ull : (std::uint64_t{4} << 32) | 5,
                        .node = part == 0 ? 0ull : (std::uint64_t{1} << 32) | 1,
                        .dispatchGeometry = 42, .count = 12, .flag = static_cast<std::uint8_t>(part == 0 ? 0 : 193)}, [] {});
                    capture.Observe({.thread = 7, .site = Site::ControlledCommit,
                        .geometry = 701, .morphData = 123, .auxiliary = part == 0 ? 0u : 0x3E800000u,
                        .node = 12, .dispatchGeometry = 42, .count = 12}, [] {});
                    capture.Observe({.thread = 7, .site = Site::ControlledAdmission,
                        .shape = 1, .geometry = 701, .morphData = 123,
                        .base = part == 0 ? 0u : 0x3E800000u,
                        .resourceArgument = part == 0 ? 0u : 0x3E800000u,
                        .auxiliary = 0x3F800000u, .node = 12,
                        .dispatchGeometry = 42, .count = 12}, [] {});
                    capture.Observe({.thread = 7, .site = Site::ContinuousSession,
                        .geometry = 701, .morphData = 123, .base = 1, .resourceArgument = 1,
                        .node = 12, .dispatchGeometry = 42}, [] {});
                    capture.Observe({.thread = 7, .site = Site::RetargetPlan,
                        .geometry = 123, .morphData = 123,
                        .auxiliary = part == 0 ? 0ull : (std::uint64_t{2} << 32) | 0x3E800000,
                        .node = 12, .dispatchGeometry = 42, .count = 2,
                        .flag = static_cast<std::uint8_t>(part == 0 ? 207 : 239)}, [] {});
                }, snapshot);
            });
        }
    });
    if (!exportWindow(std::string(path) + ".events.csv")) {
        return false;
    }
    capture.Start({std::chrono::seconds(5), 0, 5});
    for (int call = 0; call < 4; ++call) {
        capture.Observe({.thread = 7, .site = Site::SingleDispatch}, [] {});
    }
    if (!exportWindow(std::string(path) + ".full.csv")) {
        return false;
    }

    capture.Start({std::chrono::seconds(5), 42});
    capture.Observe({.thread = 7, .site = Site::BatchDispatch, .dispatchGeometry = 126}, [] {});
    std::latch entered{1};
    std::latch release{1};
    std::thread worker([&] {
        capture.Observe({.thread = 8, .site = Site::AnimationUpdate}, [&] {
            entered.count_down();
            release.wait();
            for (std::size_t call = 0; call < Capture::kScopeCapacity; ++call) {
                capture.Observe({.thread = 8, .site = Site::HeadBatch}, [] {});
            }
        });
        capture.Observe({.thread = 8, .site = Site::BatchDispatch, .dispatchGeometry = 42}, [] {});
    });
    entered.wait();
    capture.Observe({.thread = 7, .site = Site::BatchDispatch, .dispatchGeometry = 42}, [] {});
    release.count_down();
    worker.join();
    if (!exportWindow(std::string(path) + ".filtered.csv")) {
        return false;
    }

    capture.Start();
    const auto dispatch = [&](unsigned count) {
        capture.Observe({.thread = 7, .site = Site::BatchDispatch, .count = count}, [] {}, snapshot);
    };
    dispatch(0);
    dispatch(55);
    native.indices[0] = 54;
    dispatch(1);
    native.indices[0] = 2;
    native.weights[0] = std::numeric_limits<float>::infinity();
    dispatch(1);
    capture.Observe({.thread = 7, .site = Site::SingleDispatch, .count = 1}, [] {}, snapshot);
    struct SingleStack { std::uint32_t index; std::uint32_t padding; float weight; } single{2, 0, 0.0F};
    capture.Observe({.thread = 7, .site = Site::SingleDispatch, .count = 1}, [] {}, [&](TraceEvent& event) {
        const auto begin = reinterpret_cast<std::uintptr_t>(&single);
        CopyNativeSnapshot(event, &single.index, &single.weight, begin, begin + sizeof(single));
    });
    return exportWindow(std::string(path) + ".invalid.csv");
}
