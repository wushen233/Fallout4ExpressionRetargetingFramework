#include "pch.h"
#include "diagnostics.h"

#include "ferf/version.h"
#include "observers.h"

#include <memory>
#include <shellapi.h>
#include <shlobj.h>

namespace ferf::diagnostics
{
    namespace
    {
        Config g_config;
        std::unique_ptr<hook::Transaction> g_transaction;

        [[nodiscard]] std::filesystem::path TraceDirectory()
        {
            PWSTR raw = nullptr;
            if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &raw))) {
                return {};
            }
            std::filesystem::path result(raw);
            CoTaskMemFree(raw);
            result /= "My Games";
            result /= std::string(F4SE::GetSaveFolderName());
            result /= "F4SE";
            return result;
        }

        void OnMessage(F4SE::MessagingInterface::Message* a_message)
        {
            if (!a_message) {
                return;
            }
            const auto type = a_message->type;
            if (type == F4SE::MessagingInterface::kPreLoadGame ||
                type == F4SE::MessagingInterface::kPreSaveGame) {
                if (g_config.enableCapture) {
                    GetCapture().Stop();
                    (void)ExportTrace();
                }
                return;
            }
            if (type == F4SE::MessagingInterface::kPostLoadGame && g_config.enableCapture &&
                g_config.captureOnLoad) {
                GetCapture().SetWeightsEnabled(g_config.captureWeights);
                GetCapture().Start();
                REX::INFO("[FERF] runtime capture started");
            }
        }
    }

    Config LoadConfig()
    {
        std::error_code error;
        const auto path = std::filesystem::absolute(L"Data/F4SE/Plugins/FERF/FERF.ini", error);
        if (error) {
            return {};
        }
        return {
            GetPrivateProfileIntW(L"Diagnostics", L"EnableDispatcherHook", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"EnableResetObserver", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"EnableCapture", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"CaptureWeights", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"CaptureOnLoad", 1, path.c_str()) == 1
        };
    }

    bool InstallObservers(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        const Config& a_config,
        std::string& a_reason)
    {
        if (!a_config.enableDispatcherHook && !a_config.enableResetObserver) {
            return true;
        }
        if (g_transaction) {
            a_reason = "observer transaction already initialized";
            return false;
        }

        InstallObserverPointers(a_moduleBase, a_profile);
        const auto sites = ObserverSites(
            a_moduleBase,
            a_profile,
            a_config.enableDispatcherHook,
            a_config.enableResetObserver);
        auto transaction = std::make_unique<hook::Transaction>(sites);
        const auto status = transaction->Install(a_reason);
        switch (status) {
        case hook::Status::Installed:
            GetCapture().SetWeightsEnabled(a_config.captureWeights);
            g_transaction = std::move(transaction);
            return true;
        case hook::Status::RolledBack:
            a_reason = "observer installation rolled back";
            return false;
        case hook::Status::PreflightFailed:
            a_reason = "observer preflight failed: " + a_reason;
            return false;
        case hook::Status::QuiesceFailed:
            a_reason = "observer quiesce failed: " + a_reason;
            return false;
        case hook::Status::Partial:
            a_reason = "observer installation left residual patches: " + a_reason;
            return false;
        case hook::Status::Clean:
        default:
            a_reason = "observer installation returned unexpected state";
            return false;
        }
    }

    void RegisterMessageListener(const Config& a_config)
    {
        g_config = a_config;
        if (auto* messaging = F4SE::GetMessagingInterface()) {
            messaging->RegisterListener(&OnMessage);
        }
    }

    bool ExportTrace()
    {
        const auto directory = TraceDirectory();
        if (directory.empty()) {
            REX::WARN("[FERF] trace export skipped: documents folder unavailable");
            return false;
        }
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) {
            REX::WARN("[FERF] trace directory create failed");
            return false;
        }
        const auto csvPath = directory / "FERF-Trace.csv";
        std::ofstream csv(csvPath, std::ios::trunc);
        if (!csv) {
            REX::WARN("[FERF] trace export open failed");
            return false;
        }
        typename DiagnosticRing<TraceEvent, 1024>::Snapshot snapshot{};
        if (!GetCapture().TryExport(csv, snapshot)) {
            REX::WARN("[FERF] trace export skipped: event ring busy");
            return false;
        }

        const auto manifestPath = directory / "FERF-Trace-Manifest.json";
        std::ofstream manifest(manifestPath, std::ios::trunc);
        if (!manifest) {
            REX::WARN("[FERF] trace manifest open failed");
            return false;
        }
        manifest << "{\n"
                 << "  \"plugin\": \"FERF\",\n"
                 << "  \"version\": \"" << ferf::kVersionMajor << '.' << ferf::kVersionMinor
                 << '.' << ferf::kVersionPatch << "\",\n"
                 << "  \"runtime\": \"" << F4SE::GetRuntimeVersion().string() << "\",\n"
                 << "  \"captureMode\": \"runtime\",\n"
                 << "  \"eventCount\": " << snapshot.count << ",\n"
                 << "  \"published\": " << snapshot.published << ",\n"
                 << "  \"dropped\": " << snapshot.dropped << ",\n"
                 << "  \"overwritten\": " << snapshot.overwritten << "\n"
                 << "}\n";
        REX::INFO(
            "[FERF] trace exported events={} dropped={} overwritten={}",
            snapshot.count,
            snapshot.dropped,
            snapshot.overwritten);
        return true;
    }
}
