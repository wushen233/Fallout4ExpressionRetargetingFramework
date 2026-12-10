#pragma once

namespace ferf::diagnostics
{
    struct Config
    {
        bool enableDispatcherHook = false;
        bool enableResetObserver = false;
    };

    [[nodiscard]] Config LoadConfig();
}
