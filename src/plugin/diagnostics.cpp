#include "pch.h"
#include "diagnostics.h"

#include "ferf/version.h"
#include "observers.h"
#include "retarget_executor.h"

#include <memory>
#include <cwchar>
#include <sstream>
#include <shellapi.h>
#include <shlobj.h>

namespace ferf::diagnostics
{
    namespace
    {
        Config g_config;
        unsigned g_siteMask = 0;
        std::mutex g_lifecycle;
        bool g_capturing = false;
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
            const std::lock_guard lock(g_lifecycle);
            if (!a_message || g_siteMask == 0) {
                return;
            }
            const auto type = a_message->type;
            if (type == F4SE::MessagingInterface::kPreLoadGame ||
                type == F4SE::MessagingInterface::kPreSaveGame) {
                if (g_capturing) {
                    GetCapture().Stop();
                    g_capturing = false;
                    (void)ExportTrace();
                }
                if (type == F4SE::MessagingInterface::kPreLoadGame) { retarget::InvalidateBinding(true); }
                return;
            }
            if (type == F4SE::MessagingInterface::kPostLoadGame) {
                retarget::InvalidateBinding(!(a_message->dataLen == 1 && a_message->data));
            } else if (type == F4SE::MessagingInterface::kNewGame) {
                retarget::InvalidateBinding(false);
            }
            const bool loaded = type == F4SE::MessagingInterface::kPostLoadGame &&
                g_config.captureOnLoad && a_message->dataLen == 1 && a_message->data;
            const bool saved = type == F4SE::MessagingInterface::kPostSaveGame && g_config.captureOnSave;
            if ((loaded || saved) && g_config.enableCapture && !g_capturing) {
                const auto policy = LoadConfig();
                if (!policy.valid) {
                    REX::ERROR("[FERF] invalid CaptureGeometry; capture skipped");
                    return;
                }
                g_config.captureDurationMs = policy.captureDurationMs;
                g_config.captureGeometry = policy.captureGeometry;
                GetCapture().Start({std::chrono::milliseconds(g_config.captureDurationMs), g_config.captureGeometry});
                g_capturing = true;
                REX::INFO("[FERF] runtime capture started");
            }
        }
    }

    Config LoadConfig(bool logSource)
    {
        std::error_code error;
        const auto path = std::filesystem::absolute(L"Data/F4SE/Plugins/FERF/FERF.ini", error);
        if (error) {
            if (logSource) {
                REX::ERROR("[FERF] cannot resolve FERF.ini absolute path: {}", error.message());
            }
            return {};
        }
        if (logSource) {
            const auto file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            const auto openError = file == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
            REX::INFO("[FERF] INI requestedPath={}", path.string());
            if (file == INVALID_HANDLE_VALUE) {
                REX::WARN("[FERF] INI file open failed win32={}", openError);
            } else {
                std::array<wchar_t, 32768> resolved{};
                const auto length = GetFinalPathNameByHandleW(file, resolved.data(),
                    static_cast<DWORD>(resolved.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
                if (length && length < resolved.size()) {
                    REX::INFO("[FERF] INI openedPath={}", std::filesystem::path(resolved.data()).string());
                } else {
                    REX::WARN("[FERF] INI backing path unavailable win32={}", GetLastError());
                }
                CloseHandle(file);
            }
        }
        wchar_t geometry[32]{};
        const auto length = GetPrivateProfileStringW(L"Diagnostics", L"CaptureGeometry", L"0",
            geometry, std::size(geometry), path.c_str());
        wchar_t* end = nullptr;
        errno = 0;
        const auto token = std::wcstoull(geometry, &end, 0);
        const bool valid = length < std::size(geometry) - 1 && geometry[0] != L'-' &&
            end != geometry && *end == L'\0' && errno == 0;
        const Config config{
            GetPrivateProfileIntW(L"Diagnostics", L"EnableDispatcherHook", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"EnableResetObserver", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"EnableCapture", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"CaptureWeights", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"CaptureOnLoad", 1, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"CaptureOnSave", 0, path.c_str()) == 1,
            std::clamp(GetPrivateProfileIntW(L"Diagnostics", L"CaptureDurationMs", 500, path.c_str()), 1u, 5000u),
            token,
            GetPrivateProfileIntW(L"Diagnostics", L"QualifyResource", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"AllowVerifiedCET", 0, path.c_str()) == 1,
            valid
        };
        if (logSource) {
            REX::INFO("[FERF] INI effective EnableDispatcherHook={} EnableResetObserver={} "
                "EnableCapture={} CaptureWeights={} QualifyResource={} CaptureDurationMs={} "
                "CaptureGeometry=0x{:X} CaptureGeometryValid={} CaptureOnSave={} CaptureOnLoad={} AllowVerifiedCET={}",
                config.enableDispatcherHook, config.enableResetObserver, config.enableCapture,
                config.captureWeights, config.qualifyResource, config.captureDurationMs,
                config.captureGeometry, config.valid, config.captureOnSave, config.captureOnLoad, config.allowVerifiedCET);
        }
        return config;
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

        ConfigureNativeSnapshots(a_config.captureWeights);
        InstallObserverPointers(a_moduleBase, a_profile);
        const auto sites = ObserverSites(
            a_moduleBase,
            a_profile,
            a_config.enableDispatcherHook,
            a_config.enableResetObserver,
            a_config.qualifyResource,
            retarget::GetStatus().configured);
        auto transaction = std::make_unique<hook::Transaction>(sites);
        const auto status = transaction->Install(a_reason);
        switch (status) {
        case hook::Status::Installed:
            g_siteMask = (a_config.enableDispatcherHook ? 0x060u : 0u) |
                         (a_config.enableResetObserver ? 0x39Fu : 0u) |
                         (a_config.qualifyResource ? 0x3C00u : 0u) |
                         (retarget::GetStatus().configured ? 0x1C000u : 0u);
            g_transaction = std::move(transaction);
            REX::INFO("[FERF] observer install status=INSTALLED siteMask={:03X}", g_siteMask);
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
            g_transaction = std::move(transaction);
            REX::ERROR("[FERF] observer install status=PARTIAL uncertainSites={} reason={}. Exiting test process.",
                g_transaction->PatchedCount(), a_reason);
            TerminateProcess(GetCurrentProcess(), ERROR_INVALID_STATE);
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
            if (messaging->RegisterListener(&OnMessage)) {
                return;
            }
        }
        REX::ERROR("[FERF] could not register the trace capture listener");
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
        std::ostringstream wire;
        Capture::Snapshot snapshot{};
        std::uint64_t epoch = 0;
        if (!GetCapture().TryExport(wire, snapshot, &epoch)) {
            return false;
        }

        GUID id{};
        wchar_t captureId[39]{};
        if (FAILED(CoCreateGuid(&id)) || StringFromGUID2(id, captureId, 39) == 0) {
            return false;
        }
        const std::filesystem::path idPath(captureId);
        const auto stem = "FERF-Trace-" + idPath.string();
        const auto csvPath = directory / (stem + ".csv");
        std::ofstream csv(csvPath, std::ios::trunc);
        if (!csv) {
            REX::WARN("[FERF] trace export open failed");
            return false;
        }
        csv << wire.str();
        csv.close();
        if (!csv) {
            return false;
        }

        const auto manifestPath = directory / (stem + ".json");
        const auto stagedManifest = directory / (stem + ".json.tmp");
        std::ofstream manifest(stagedManifest, std::ios::trunc);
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
                 << "  \"schema\": 3,\n"
                 << "  \"captureId\": \"" << idPath.string() << "\",\n"
                 << "  \"captureEpoch\": " << epoch << ",\n"
                 << "  \"csv\": \"" << csvPath.filename().string() << "\",\n"
                 << "  \"installStatus\": \"INSTALLED\",\n"
                 << "  \"installedSiteMask\": " << g_siteMask << ",\n"
                 << "  \"commit\": \"" << FERF_BUILD_COMMIT << "\",\n"
                 << "  \"eventCount\": " << snapshot.count << ",\n"
                 << "  \"published\": " << snapshot.published << ",\n"
                 << "  \"dropped\": " << snapshot.dropped << ",\n"
                 << "  \"overwritten\": " << snapshot.overwritten << ",\n"
                 << "  \"lostScopes\": " << snapshot.lostScopes << ",\n"
                 << "  \"filteredEvents\": " << snapshot.filteredEvents << ",\n"
                 << "  \"capacityOmittedEvents\": " << snapshot.capacityOmittedEvents << ",\n"
                 << "  \"full\": " << (snapshot.full ? "true" : "false") << ",\n"
                 << "  \"durationMs\": " << g_config.captureDurationMs << ",\n"
                 << "  \"geometryFilter\": \"" << g_config.captureGeometry << "\",\n";
        WriteRetargetManifestTail(manifest, retarget::ManifestSnapshot());
        manifest.close();
        if (!manifest) {
            return false;
        }
        std::filesystem::rename(stagedManifest, manifestPath, error);
        if (error) {
            return false;
        }
        REX::INFO(
            "[FERF] trace exported events={} dropped={} overwritten={}",
            snapshot.count,
            snapshot.dropped,
            snapshot.overwritten);
        return true;
    }
}
