#include "ferf/diagnostic_capture.h"
#include "ferf/patch_transaction.h"

#include <sstream>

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
    capture.Start();
    capture.Observe({.site = Site::ResetCall1, .shape = 42}, [&] {
        capture.Observe({.site = Site::FeatureCommit, .geometry = 84}, [] {});
    });
    capture.Stop();
    capture.Observe({.site = Site::SingleDispatch}, [] {});
    std::ostringstream output;
    typename ferf::DiagnosticRing<TraceEvent, 1024>::Snapshot snapshot{};
    return capture.TryExport(output, snapshot) &&
           output.str().starts_with("published,4,dropped,0,overwritten,0\n") &&
           output.str().contains(",84,") &&
           output.str().contains(",1,1,1,") &&
           output.str().contains(",UNKNOWN,UNKNOWN");
}
