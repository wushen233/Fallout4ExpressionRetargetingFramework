#include "pch.h"

#include "runtime_gate.h"

namespace ferf::runtime
{
    namespace
    {
        constexpr std::array<std::uint8_t, 16> kApplyMorphsPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08,
            0x48, 0x89, 0x6C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18,
            0x57
        };

        constexpr std::array<std::uint8_t, 16> kResetHelperPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18,
            0x57, 0x48, 0x83, 0xEC, 0x30, 0x48
        };

        constexpr std::array<std::uint8_t, 16> kCommitPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08,
            0x48, 0x89, 0x6C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18, 0x57
        };

        constexpr std::array<std::uint8_t, 16> kFeatureCommitPrologue{
            0x48, 0x8B, 0xC4, 0x44, 0x88, 0x48, 0x20, 0x41,
            0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x89, 0x68
        };

        constexpr std::array<std::uint8_t, 16> kOgHeadBatchPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81,
            0xEC, 0xF0, 0x01, 0x00, 0x00, 0xF3, 0x0F, 0x10
        };

        constexpr std::array<std::uint8_t, 16> kAeHeadBatchPrologue{
            0x40, 0x53, 0x48, 0x81, 0xEC, 0xF0, 0x01, 0x00,
            0x00, 0xF3, 0x0F, 0x10, 0x05, 0x27, 0x0B, 0x24
        };

        constexpr std::array<std::uint8_t, 16> kUpdatePrologue{
            0x4C, 0x8B, 0xDC, 0x53, 0x48, 0x81, 0xEC, 0x90,
            0x00, 0x00, 0x00, 0x0F, 0xB7, 0x81, 0x32, 0x01
        };
        constexpr std::array<std::uint8_t, 16> kOgResolvePrologue{
            0x48, 0x89, 0x5C, 0x24, 0x18, 0x57, 0x48, 0x83,
            0xEC, 0x20, 0x33, 0xFF, 0x48, 0x85, 0xC9, 0x74
        };
        constexpr std::array<std::uint8_t, 16> kAeResolvePrologue{
            0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x85,
            0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85
        };

        // Evidence: FERF-01 native binary audit. Both profiles share the same
        // first-16-byte prologue, but the RVAs and CALL displacements differ.
        constexpr Profile kOg{
            Kind::Og110163,
            "OG 1.10.163 (1.10.163.0)",
            0x683C90,
            kApplyMorphsPrologue,
            0x685E0E,
            0x685EA2,
            0x678E40,
            kResetHelperPrologue,
            0x685B56,
            0x685BC8,
            0x1BC3540,
            kCommitPrologue,
            0x1BC3650,
            kFeatureCommitPrologue,
            0x678F68,
            0x678F25,
            0x685C0F,
            0x685C80,
            kOgHeadBatchPrologue, 0x685A60, 0x6861D2, 0xD39740, 0x685B08, 0x687D80
        };

        constexpr Profile kAe{
            Kind::Ae111240,
            "AE 1.11.240 (1.11.240.0)",
            0x6E6980,
            kApplyMorphsPrologue,
            0x6E8CDB,
            0x6E8D62,
            0x6DE390,
            kResetHelperPrologue,
            0x6E87F4,
            0x6E886A,
            0x16E4F60,
            kCommitPrologue,
            0x16E5060,
            kFeatureCommitPrologue,
            0x6DE47E,
            0x6DE456,
            0x6E88B1,
            0x6E8920,
            kAeHeadBatchPrologue, 0x6E86F0, 0x6E90B3, 0xC348C0, 0x6E87A6, 0x6EA7B0
        };
    }

    const Profile& Select(const REL::Version& a_version) noexcept
    {
        static constexpr Profile unsupported{};
        if (a_version == F4SE::RUNTIME_1_10_163) {
            return kOg;
        }
        if (a_version == F4SE::RUNTIME_1_11_240) {
            return kAe;
        }
        return unsupported;
    }

    namespace
    {
        [[nodiscard]] bool IsReadable(std::uintptr_t a_address, std::size_t a_size)
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(reinterpret_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
                return false;
            }
            if (info.State != MEM_COMMIT) {
                return false;
            }
            if ((info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                return false;
            }
            const auto protect = info.Protect & 0xFF;
            if (protect == PAGE_EXECUTE) {
                return false;
            }
            const auto regionEnd = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
            return a_address + a_size <= regionEnd;
        }

        [[nodiscard]] bool VerifyCallSite(
            std::uintptr_t a_moduleBase,
            std::uint32_t a_callRva,
            std::uint32_t a_expectedTargetRva,
            std::string& a_reason)
        {
            const auto address = a_moduleBase + a_callRva;
            if (!IsReadable(address, 5)) {
                a_reason = "CALL site is not readable";
                return false;
            }
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
            if (bytes[0] != 0xE8) {
                a_reason = "CALL site does not start with E8";
                return false;
            }
            std::int32_t displacement = 0;
            std::memcpy(&displacement, bytes + 1, sizeof(displacement));
            const auto target = address + 5 + static_cast<std::intptr_t>(displacement);
            const auto expected = a_moduleBase + a_expectedTargetRva;
            if (target != expected) {
                a_reason = "CALL target does not match its audited RVA";
                return false;
            }
            return true;
        }

        [[nodiscard]] bool VerifyFunction(
            std::uintptr_t a_moduleBase,
            std::uint32_t a_rva,
            const std::array<std::uint8_t, 16>& a_prologue,
            std::string_view a_name,
            std::string& a_reason)
        {
            const auto address = a_moduleBase + a_rva;
            if (!IsReadable(address, a_prologue.size())) {
                a_reason = std::string(a_name) + " is not readable";
                return false;
            }
            if (std::memcmp(
                    reinterpret_cast<const void*>(address),
                    a_prologue.data(),
                    a_prologue.size()) != 0) {
                a_reason = std::string(a_name) + " prologue fingerprint mismatch";
                return false;
            }
            return true;
        }
    }

    bool VerifyWeightCallers(std::uintptr_t moduleBase) noexcept
    {
        // OG-only. Check the stack setup and each argument sequence used by
        // the audited direct CALL sites before enabling bounded reads.
        constexpr unsigned char batchSetup[]{
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xF0, 0x01, 0x00, 0x00
        };
        constexpr unsigned char batchArgs[]{
            0x48, 0x8B, 0x4F, 0x20, 0x48, 0x8D, 0x44, 0x24, 0x30, 0x4C, 0x8D, 0x8C,
            0x24, 0x10, 0x01, 0x00, 0x00, 0x48, 0x2B, 0xD0, 0x48, 0x8B, 0x07, 0x4C,
            0x8D, 0x44, 0x24, 0x30, 0x48, 0xC1, 0xFA, 0x02, 0x48, 0x89, 0x44, 0x24, 0x20
        };
        constexpr unsigned char singleSetup[]{
            0xF3, 0x0F, 0x11, 0x54, 0x24, 0x18, 0x89, 0x54, 0x24, 0x10, 0x55, 0x48, 0x83, 0xEC, 0x40
        };
        constexpr unsigned char singleArgs[]{
            0x4C, 0x8D, 0x4C, 0x24, 0x60, 0x4C, 0x8D, 0x44, 0x24, 0x58, 0xBA, 0x01,
            0x00, 0x00, 0x00, 0x48, 0x8B, 0xC8, 0x48, 0x89, 0x7C, 0x24, 0x20
        };
        const auto matches = [moduleBase](std::uintptr_t rva, auto& bytes) {
            const auto address = moduleBase + rva;
            return IsReadable(address, sizeof(bytes)) &&
                std::memcmp(reinterpret_cast<const void*>(address), bytes, sizeof(bytes)) == 0;
        };
        return matches(0x685C80, batchSetup) && matches(0x685DE9, batchArgs) &&
            matches(0x685E30, singleSetup) && matches(0x685E8B, singleArgs);
    }

    namespace
    {
        constexpr std::uint64_t kEvaluatorHash = 0x483026B38F329DCFull;

        std::uint64_t HashBytes(std::span<const unsigned char> bytes) noexcept
        {
            std::uint64_t hash = 0xCBF29CE484222325ull;
            for (const auto byte : bytes) {
                hash = (hash ^ byte) * 0x100000001B3ull;
            }
            return hash;
        }

        template<class Storage>
        bool ReadCurrent(std::uintptr_t address, Storage& bytes) noexcept
        {
            SIZE_T size = 0;
            return address != 0 && ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<const void*>(address), &bytes, sizeof(bytes), &size) && size == sizeof(bytes);
        }

        std::uintptr_t JumpTarget(std::uintptr_t address) noexcept
        {
            std::array<unsigned char, 6> bytes{};
            if (!ReadCurrent(address, bytes)) {
                return 0;
            }
            std::int32_t displacement = 0;
            if (bytes[0] == 0xE9) {
                std::memcpy(&displacement, bytes.data() + 1, sizeof(displacement));
                return address + 5 + static_cast<std::intptr_t>(displacement);
            }
            if (bytes[0] == 0xFF && bytes[1] == 0x25) {
                std::memcpy(&displacement, bytes.data() + 2, sizeof(displacement));
                std::uintptr_t target = 0;
                if (ReadCurrent(address + 6 + static_cast<std::intptr_t>(displacement), target)) {
                    return target;
                }
            }
            return 0;
        }
    }

    std::string_view BackendName(EvaluatorBackend backend) noexcept
    {
        switch (backend) {
        case EvaluatorBackend::VanillaNative: return "VanillaNative";
        case EvaluatorBackend::VerifiedCET: return "VerifiedCET";
        default: return "UnknownModified";
        }
    }

    EvaluatorBackend IdentifyEvaluatorBackend(std::uintptr_t moduleBase) noexcept
    {
        constexpr auto unknown = EvaluatorBackend::UnknownModified;
        const auto entry = moduleBase + 0x682290;
        std::array<unsigned char, 0x38> native{};
        if (!ReadCurrent(entry, native)) {
            return unknown;
        }
        if (HashBytes(native) == kEvaluatorHash) {
            return EvaluatorBackend::VanillaNative;
        }
        if (native[0] != 0xE9 || native[5] != 0xCC || native[6] != 0xCC) {
            return unknown;
        }
        const auto relay = JumpTarget(entry);
        std::uint16_t relayOpcode = 0;
        if (!ReadCurrent(relay, relayOpcode) || relayOpcode != 0x25FF) {
            return unknown;
        }
        const auto target = JumpTarget(relay);
        MEMORY_BASIC_INFORMATION memory{};
        if (!target || !VirtualQuery(reinterpret_cast<const void*>(target), &memory, sizeof(memory)) ||
            memory.Type != MEM_IMAGE) {
            return unknown;
        }
        const auto module = reinterpret_cast<std::uintptr_t>(memory.AllocationBase);
        if (target != module + 0x4AA80) {
            return unknown;
        }
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!ReadCurrent(module, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
            dos.e_lfanew <= 0 || dos.e_lfanew >= 0x1000 ||
            !ReadCurrent(module + dos.e_lfanew, nt) || nt.Signature != IMAGE_NT_SIGNATURE ||
            nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt.FileHeader.TimeDateStamp != 0x6B0D9E9A || nt.OptionalHeader.SizeOfImage != 0xBBA000) {
            return unknown;
        }
        std::array<unsigned char, 0x214> wrapper{};
        if (!ReadCurrent(target, wrapper) || HashBytes(wrapper) != 0x0C4B08CB2614BD83ull) {
            return unknown;
        }

        // Validate the wrapper's original-function slot without invoking it.
        // The stolen bytes and unchanged suffix must reconstruct the audited entry.
        std::uintptr_t original = 0;
        std::array<unsigned char, 7> stolen{};
        if (!ReadCurrent(module + 0x7B6E28, original) || !ReadCurrent(original, stolen) ||
            JumpTarget(original + stolen.size()) != entry + stolen.size()) {
            return unknown;
        }
        std::ranges::copy(stolen, native.begin());
        return HashBytes(native) == kEvaluatorHash ? EvaluatorBackend::VerifiedCET : unknown;
    }

    QualificationResult VerifyQualificationSites(std::uintptr_t moduleBase, bool allowCet)
    {
        struct Fingerprint
        {
            std::string_view name;
            std::uintptr_t rva;
            std::size_t extent;
            std::uint64_t expected;
        };
        constexpr Fingerprint regions[]{
            {"FeatureCommit", 0x1BC3650, 0x1B7, 0xFD480E3698EF9824ull},
            {"PackedPositionWriter", 0x1BC40C0, 0x2F9, 0x2DB3E70B582F8B40ull},
            {"ApplyMorphs", 0x683C90, 0x170, 0x56E106C9130835A7ull},
            {"GeometryEvaluator", 0x682290, 0x38, 0x483026B38F329DCFull}
        };
        // The mapped executable is a diagnostic reference only. Its region
        // must match the existing audited fingerprint before any byte comparison.
        std::array<wchar_t, 32768> path{};
        const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        const auto file = length && length < path.size() ?
            CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) : INVALID_HANDLE_VALUE;
        const auto section = file != INVALID_HANDLE_VALUE ?
            CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr) : nullptr;
        const auto* disk = section ? MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0) : nullptr;
        if (section) {
            CloseHandle(section);
        }
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
        }
        struct Mapping
        {
            const void* view;
            ~Mapping() { if (view) UnmapViewOfFile(view); }
        } mapping{disk};
        REX::INFO("[FERF] qualification executablePath={} diskReferenceMapped={}",
            length && length < path.size() ? std::filesystem::path(path.data()).string() : "UNKNOWN",
            disk != nullptr);

        QualificationResult result;
        result.backend = IdentifyEvaluatorBackend(moduleBase);
        REX::INFO("[FERF] evaluator backend={} allowVerifiedCET={} numericalQualification=false writeEligible=false",
            BackendName(result.backend), allowCet);
        for (const auto& region : regions) {
            const auto address = moduleBase + region.rva;
            MEMORY_BASIC_INFORMATION page{};
            const auto queried = VirtualQuery(reinterpret_cast<const void*>(address), &page, sizeof(page)) != 0;
            std::array<unsigned char, 0x2F9> liveBytes{};
            const auto live = std::span(liveBytes).first(region.extent);
            SIZE_T read = 0;
            const auto readable = queried && IsReadable(address, region.extent) &&
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                    live.data(), live.size(), &read) && read == live.size();
            const auto actual = readable ? HashBytes(live) : 0;
            const auto passed = readable && actual == region.expected;
            const bool verifiedCet = region.rva == 0x682290 && readable && allowCet &&
                result.backend == EvaluatorBackend::VerifiedCET;
            result.failed += !passed && !verifiedCet;
            REX::INFO("[FERF] QualificationRegion={} RVA=0x{:X} Size=0x{:X} ExpectedFNV={:016X} "
                "ActualFNV={} Readable={} VirtualQuery={} State=0x{:X} Protect=0x{:X} Result={} Qualification={}",
                region.name, region.rva, region.extent, region.expected,
                readable ? std::format("{:016X}", actual) : "UNAVAILABLE",
                readable, queried, page.State, page.Protect, passed ? "PASS" : "FAIL",
                verifiedCet ? "CET_READ_ONLY" : passed ? "NATIVE" : "REJECTED");

            if (passed || !readable || !disk) {
                continue;
            }
            std::array<unsigned char, 0x2F9> expectedBytes{};
            const auto expected = std::span(expectedBytes).first(region.extent);
            const auto diskAddress = reinterpret_cast<std::uintptr_t>(disk) + region.rva;
            MEMORY_BASIC_INFORMATION diskPage{};
            if (!VirtualQuery(reinterpret_cast<const void*>(diskAddress), &diskPage, sizeof(diskPage)) ||
                diskPage.AllocationBase != disk ||
                !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(diskAddress),
                    expected.data(), expected.size(), &read) || read != expected.size()) {
                REX::WARN("[FERF] {} difference unavailable: disk region unreadable", region.name);
                continue;
            }
            const auto diskHash = HashBytes(expected);
            if (diskHash != region.expected) {
                REX::WARN("[FERF] {} difference unavailable: disk FNV={:016X} differs from audited reference",
                    region.name, diskHash);
                continue;
            }

            const auto first = std::mismatch(live.begin(), live.end(), expected.begin()).first;
            const auto offset = static_cast<std::size_t>(first - live.begin());
            const auto start = offset < 4 ? 0 : offset - 4;
            const auto end = std::min(region.extent, start + 12);
            std::string before, after;
            for (auto index = start; index < end; ++index) {
                before += std::format("{:02X} ", expected[index]);
                after += std::format("{:02X} ", live[index]);
            }
            REX::WARN("[FERF] {} FirstDifferentRVA=0x{:X} ContextRVA=0x{:X} ExpectedBytes=[{}] ActualBytes=[{}]",
                region.name, region.rva + offset, region.rva + start, before, after);
            for (auto index = start; index <= offset && index < live.size(); ++index) {
                const auto opcode = live[index];
                const bool relative = (opcode == 0xE8 || opcode == 0xE9) &&
                    live.size() - index >= 5 && offset - index < 5;
                const bool indirect = opcode == 0xFF && live.size() - index >= 6 &&
                    live[index + 1] == 0x25 && offset - index < 6;
                if (!relative && !indirect) {
                    continue;
                }
                std::int32_t displacement = 0;
                std::memcpy(&displacement, live.data() + index + (relative ? 1 : 2), sizeof(displacement));
                const auto target = address + index + (relative ? 5 : 6) + static_cast<std::intptr_t>(displacement);
                REX::WARN("[FERF] {} branch candidate RVA=0x{:X} opcode={} {}=0x{:X}; instruction boundary and owner unverified",
                    region.name, region.rva + index, indirect ? "FF25" : opcode == 0xE8 ? "E8" : "E9",
                    indirect ? "indirectionSlot" : "target", target);
            }
        }
        return result;
    }

    bool VerifyOgResourceChain(std::uintptr_t moduleBase) noexcept
    {
        // Resolver, holder traversal, extra-data lookup and index search, OG only.
        std::array<unsigned char, 0x89> resolver{};
        std::array<unsigned char, 0xC3> holder{};
        std::array<unsigned char, 0x44> lookup{};
        std::array<unsigned char, 0xA8> search{};
        std::array<unsigned char, 0xC5> extra{};
        return ReadCurrent(moduleBase + 0x687D80, resolver) && HashBytes(resolver) == 0xA3E58115FCB0F27Aull &&
            ReadCurrent(moduleBase + 0x67EBD0, holder) && HashBytes(holder) == 0xCFA8745A98CE5DACull &&
            ReadCurrent(moduleBase + 0x1B97A10, lookup) && HashBytes(lookup) == 0xA1351A896CB56FC2ull &&
            ReadCurrent(moduleBase + 0x1B969F0, search) && HashBytes(search) == 0xE5BB8B10E16BE25Cull &&
            ReadCurrent(moduleBase + 0x1B982B0, extra) && HashBytes(extra) == 0xE2958C95995B1277ull;
    }

    bool VerifyOgCpuIndexLayout(std::uintptr_t moduleBase) noexcept
    {
        // OG 1.10.163: index binding offset, CPU upload source, GPU destination.
        std::array<unsigned char, 0x1D> bind{};
        std::array<unsigned char, 0x1B> source{};
        std::array<unsigned char, 0x52> destination{};
        return ReadCurrent(moduleBase + 0x1D0C06F, bind) && HashBytes(bind) == 0x464C44F2A919912Aull &&
            ReadCurrent(moduleBase + 0x1D4B413, source) && HashBytes(source) == 0x91E3474727E206E9ull &&
            ReadCurrent(moduleBase + 0x1D4B470, destination) && HashBytes(destination) == 0x60CBD112078E8A60ull;
    }

    bool VerifyExecutorSites(std::uintptr_t moduleBase) noexcept
    {
        struct Region
        {
            std::uintptr_t rva;
            std::size_t extent;
            std::uint64_t hash;
        };
        constexpr Region regions[]{
            { 0x1BC3460, 0x24, 0x757E417A9B2CEA5Eull },
            { 0x1BC3490, 0x27, 0x6DE5CF377030F7D9ull },
            { 0x1D27930, 0x81, 0xB4DEA3E39E15F0F8ull },
            { 0x6822C8, 0x2A5, 0xEF101CF35EDB3D50ull },
            { 0x682A90, 0x4C0, 0xEE935A01F26A0B6Aull },
            { 0x6945C0, 0x9E, 0xAB37703439D19493ull },
            { 0x2CEAEA0, 0x40, 0x2DDA9C89E5E79E2Dull },
            { 0x244D0, 0x7B, 0x55EB33FE5675B20Dull },
            { 0x1BC3540, 0xFC, 0x504F1EF31F34F5F5ull },
            { 0x1BC3650, 0x1C3, 0xDBBD71CC8C073599ull },
            { 0x1BB1620, 0x18, 0xE01523B8097DDF89ull }
        };
        for (const auto& region : regions) {
            const auto address = moduleBase + region.rva;
            if (!IsReadable(address, region.extent)) {
                return false;
            }
            auto hash = std::uint64_t{ 0xCBF29CE484222325ull };
            const auto* bytes = reinterpret_cast<const unsigned char*>(address);
            for (std::size_t index = 0; index < region.extent; ++index) {
                hash = (hash ^ bytes[index]) * 0x100000001B3ull;
            }
            if (hash != region.hash) {
                return false;
            }
        }
        std::string reason;
        return VerifyCallSite(moduleBase, 0x683DFB, 0x682290, reason) &&
            VerifyCallSite(moduleBase, 0x682366, 0x1D27930, reason) &&
            VerifyCallSite(moduleBase, 0x68251E, 0x1BC3650, reason) &&
            VerifyCallSite(moduleBase, 0x682528, 0x1BC3540, reason) &&
            VerifyCallSite(moduleBase, 0x1BC3708, 0x1BC40C0, reason) &&
            VerifyCallSite(moduleBase, 0x1BC372B, 0x1BC40C0, reason) &&
            VerifyCallSite(moduleBase, 0x1BC374E, 0x1BC40C0, reason);
    }

    bool VerifyImage(
        const Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason)
    {
        if (a_profile.kind == Kind::Unsupported) {
            a_reason = "unsupported runtime profile";
            return false;
        }
        const auto function = a_moduleBase + a_profile.applyMorphsRva;
        if (!IsReadable(function, a_profile.applyMorphsPrologue.size())) {
            a_reason = "ApplyMorphs is not readable";
            return false;
        }
        if (std::memcmp(
                reinterpret_cast<const void*>(function),
                a_profile.applyMorphsPrologue.data(),
                a_profile.applyMorphsPrologue.size()) != 0) {
            a_reason = "ApplyMorphs prologue fingerprint mismatch";
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.batchCallRva,
                a_profile.applyMorphsRva,
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.singleCallRva,
                a_profile.applyMorphsRva,
                a_reason)) {
            return false;
        }
        if (!VerifyFunction(
                a_moduleBase,
                a_profile.resetHelperRva,
                a_profile.resetHelperPrologue,
                "reset helper",
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.resetCall1Rva,
                a_profile.resetHelperRva,
                a_reason) ||
            !VerifyCallSite(
                a_moduleBase,
                a_profile.resetCall2Rva,
                a_profile.resetHelperRva,
                a_reason)) {
            return false;
        }
        if (!VerifyFunction(
                a_moduleBase,
                a_profile.normalCommitRva,
                a_profile.normalCommitPrologue,
                "normal reset commit",
                a_reason) ||
            !VerifyFunction(
                a_moduleBase,
                a_profile.featureCommitRva,
                a_profile.featureCommitPrologue,
                "feature reset commit",
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.normalCommitCallRva,
                a_profile.normalCommitRva,
                a_reason) ||
            !VerifyCallSite(
                a_moduleBase,
                a_profile.featureCommitCallRva,
                a_profile.featureCommitRva,
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.headBatchCallRva,
                a_profile.headBatchWrapperRva,
                a_reason) ||
            !VerifyFunction(
                a_moduleBase,
                a_profile.headBatchWrapperRva,
                a_profile.headBatchWrapperPrologue,
                "head batch wrapper",
                a_reason)) {
            return false;
        }
        return VerifyFunction(a_moduleBase, a_profile.updateRva, kUpdatePrologue, "update loop", a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.animationUpdateCallRva, a_profile.updateRva, a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.forceResetCallRva, a_profile.updateRva, a_reason) &&
            VerifyFunction(a_moduleBase, a_profile.resolveHeadPartRva,
                a_profile.kind == Kind::Ae111240 ? kAeResolvePrologue : kOgResolvePrologue,
                "head-part morph-data resolver", a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.resolveHeadPartCallRva, a_profile.resolveHeadPartRva, a_reason);
    }
}
