#include "pch.h"
#include "diagnostics.h"

namespace ferf::diagnostics
{
    Config LoadConfig()
    {
        std::error_code error;
        const auto path = std::filesystem::absolute(L"Data/F4SE/Plugins/FERF/FERF.ini", error);
        if (error) {
            return {};
        }
        return {
            GetPrivateProfileIntW(L"Diagnostics", L"EnableDispatcherHook", 0, path.c_str()) == 1,
            GetPrivateProfileIntW(L"Diagnostics", L"EnableResetObserver", 0, path.c_str()) == 1
        };
    }
}
