#include "pch.h"

#include "diagnostics.h"
#include "observers.h"
#include "retarget_executor.h"
#include "ferf/version.h"
#include "runtime_gate.h"

#define MAKE_EXE_VERSION_EX(major, minor, build, sub) \
    ((((major) & 0xFF) << 24) | (((minor) & 0xFF) << 16) | (((build) & 0xFFF) << 4) | ((sub) & 0xF))
#define MAKE_EXE_VERSION(major, minor, build) MAKE_EXE_VERSION_EX(major, minor, build, 0)

namespace
{
    [[nodiscard]] std::uintptr_t GameModuleBase()
    {
        return reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    }

    bool Initialize(const F4SE::LoadInterface* a_f4se)
    {
        F4SE::Init(a_f4se);

        const auto runtime = F4SE::GetRuntimeVersion();
        const auto& profile = ferf::runtime::Select(runtime);
        REX::INFO(
            "[FERF] v{}.{}.{} stage={} runtime={} profile={}",
            ferf::kVersionMajor,
            ferf::kVersionMinor,
            ferf::kVersionPatch,
            ferf::kStage,
            runtime.string(),
            profile.name.empty() ? "unsupported"sv : profile.name);

        if (profile.kind == ferf::runtime::Kind::Unsupported) {
            REX::WARN(
                "[FERF] fail-closed: runtime {} is outside the supported OG 1.10.163 / AE 1.11.240 profiles; "
                "no hooks or engine calls are installed.",
                runtime.string());
            return true;
        }

        const auto base = GameModuleBase();
        std::string reason;
        if (!ferf::runtime::VerifyImage(profile, base, reason)) {
            REX::ERROR(
                "[FERF] fail-closed: runtime image verification failed for {}: {}",
                profile.name,
                reason);
            return true;
        }
        REX::INFO("[FERF] runtime image fingerprints verified for {}", profile.name);

        const auto config = ferf::diagnostics::LoadConfig(true);
        const auto retargetConfig = ferf::retarget::LoadConfig();
        if (retargetConfig.enabled) {
            if (retargetConfig.strict && runtime != F4SE::RUNTIME_1_10_163) return true;
            if (!config.qualifyResource || !config.enableDispatcherHook ||
                !config.enableResetObserver || !config.enableCapture ||
                ferf::runtime::IdentifyEvaluatorBackend(base) == ferf::runtime::EvaluatorBackend::UnknownModified) {
                REX::ERROR("[FERF] retarget executor requires qualified observer capture and a recognized evaluator backend");
                return true;
            }
            if (!ferf::runtime::VerifyExecutorSites(base)) {
                REX::ERROR("[FERF] retarget executor site fingerprints differ");
                return true;
            }
            const auto status = ferf::retarget::Configure(
                retargetConfig, base, ferf::runtime::IdentifyEvaluatorBackend(base));
            REX::INFO("[FERF] retarget executor configured={} assetValid={} shadowReady={} "
                "writeRequested={} writeEligible={} reason={}",
                status.configured, status.assetValid, status.shadowReady,
                retargetConfig.write, status.writeEligible, status.reason);
            if (!status.configured || !status.shadowReady) {
                REX::ERROR("[FERF] retarget executor refused");
                return true;
            }
        }
        if (config.qualifyResource && runtime == F4SE::RUNTIME_1_10_163) {
            const auto configReady = config.enableDispatcherHook && config.enableResetObserver &&
                config.enableCapture && config.valid;
            if (!configReady) {
                REX::ERROR("[FERF] qualification configuration missing or invalid: {}{}{}{}",
                    config.enableDispatcherHook ? "" : "EnableDispatcherHook=1 ",
                    config.enableResetObserver ? "" : "EnableResetObserver=1 ",
                    config.enableCapture ? "" : "EnableCapture=1 ",
                    config.valid ? "" : "valid CaptureGeometry");
            }
            const auto qualification = ferf::runtime::VerifyQualificationSites(base, config.allowVerifiedCET);
            if (!configReady || qualification.failed != 0 ||
                qualification.backend == ferf::runtime::EvaluatorBackend::UnknownModified) {
                REX::ERROR("[FERF] qualification refused configurationReady={} fingerprintFailures={}",
                    configReady, qualification.failed);
                return true;
            }
            ferf::diagnostics::SetEvaluatorBackend(qualification.backend);
        }
        if (config.enableDispatcherHook || config.enableResetObserver) {
            if (!config.valid || (config.captureWeights && (!config.enableDispatcherHook || !config.enableCapture))) {
                REX::ERROR("[FERF] invalid capture configuration");
                return true;
            }
            if (runtime != F4SE::RUNTIME_1_10_163) {
                REX::ERROR("[FERF] the isolated observer experiment requires OG 1.10.163");
                return true;
            }
            if (config.captureWeights && !ferf::runtime::VerifyWeightCallers(base)) {
                REX::ERROR("[FERF] native snapshot caller fingerprints differ");
                return true;
            }
            if (!ferf::diagnostics::InstallObservers(profile, base, config, reason)) {
                REX::ERROR("[FERF] isolated observer installation failed: {}. Exiting test process.", reason);
                TerminateProcess(GetCurrentProcess(), ERROR_INVALID_STATE);
                return true;
            }
            REX::INFO("[FERF] runtime observer hooks installed");
            if (config.enableCapture) {
                ferf::diagnostics::RegisterMessageListener(config);
            }
        } else {
            REX::INFO("[FERF] observer hooks disabled");
        }
        return true;
    }
}

F4SE_EXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
    if (!a_f4se || !a_info) {
        return false;
    }
    a_info->infoVersion = F4SE::PluginInfo::kVersion;
    a_info->name = PLUGIN_NAME;
    a_info->version = MAKE_EXE_VERSION(PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH);
    return !a_f4se->IsEditor();
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
    return Initialize(a_f4se);
}
