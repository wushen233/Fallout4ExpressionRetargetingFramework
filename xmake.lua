set_project("Fallout4ExpressionRetargetingFramework")
set_version("0.3.13")
set_languages("c++23")
set_warnings("allextra")
set_encodings("utf-8")
set_defaultmode("release")

add_rules("mode.debug", "mode.release", "mode.releasedbg")

add_cxxflags("/utf-8", { force = true, tools = { "msvc", "clang-cl" } })

option("ferf_build_plugin")
    set_default(false)
    set_showmenu(true)
    set_description("Build the F4SE diagnostic plugin")
option_end()

target("ferf_core")
    set_kind("static")
    add_files("src/core/**.cpp")
    add_headerfiles("include/ferf/**.h")
    add_includedirs("include", { public = true })
    set_group("FERF")

target("ferf_benchmark")
    set_kind("binary")
    set_default(false)
    add_deps("ferf_core")
    add_files("tests/benchmark/batch.cpp")

target("ferf_tests")
    set_kind("binary")
    add_deps("ferf_core")
    add_files("tests/unit/**.cpp", "src/plugin/hook_installer.cpp")
    add_defines("FERF_TEST_INSTALLER_FAULTS")
    add_includedirs("include")
    set_group("FERF")

-- The explicit standalone root is also a build opt-in. Include its options
-- on the first config parse, rather than relying on a cached ferf_build_plugin.
local upstream_root = os.getenv("FERF_COMMONLIBF4_ROOT")
local standalone = upstream_root and upstream_root ~= ""
if has_config("ferf_build_plugin") or standalone then
    local commonlibf4_path = upstream_root
    if commonlibf4_path and commonlibf4_path ~= "" then
        -- Standalone compile check against an explicitly selected upstream clone.
        commonlibf4_path = path.absolute(commonlibf4_path)
        if not os.isfile(path.join(commonlibf4_path, "xmake.lua")) then
            error("FERF_COMMONLIBF4_ROOT must point to a recursive CommonLibF4 checkout")
        end
    else
        local workspace_root = os.getenv("FO4_WORKSPACE_ROOT")
        if not workspace_root or workspace_root == "" then
            error("FO4_WORKSPACE_ROOT or FERF_COMMONLIBF4_ROOT is required for the FERF plugin build")
        end
        includes(path.join(workspace_root, "shared", "xmake", "commonlibf4.lua"))
        commonlibf4_path = resolve_commonlib4(os.scriptdir())
    end
    includes(commonlibf4_path)

    target("FERF")
        set_kind("shared")
        set_group("FERF")
        add_rules("commonlibf4.plugin", {
            name = "FERF",
            author = "wushen233",
            description = "Fallout 4 Expression Retargeting Framework",
            version = "0.3.13",
            plugin_template = path.join(os.scriptdir(), "config", "commonlibf4-plugin.cpp.in"),
            options = {
                sig_scanning = false,
                address_library = false,
                no_struct_use = false,
                layout_dependent = true
            }
        })
        add_deps("commonlibf4", "ferf_core")
        add_files("src/plugin/**.cpp")
        add_headerfiles("src/plugin/**.h")
        add_includedirs("include", "src/plugin")
        set_pcxxheader("src/plugin/pch.h")
        add_defines(
            'PLUGIN_NAME="FERF"',
            "PLUGIN_VERSION_MAJOR=0",
            "PLUGIN_VERSION_MINOR=3",
            "PLUGIN_VERSION_PATCH=12"
        )
        on_load(function (target)
            local commit = os.iorunv("git", {"rev-parse", "HEAD"}, {curdir = os.scriptdir()}):trim()
            local status = os.iorunv("git", {"status", "--porcelain"}, {curdir = os.scriptdir()})
            if status:trim() ~= "" then
                commit = "UNKNOWN"
            end
            target:add("defines", 'FERF_BUILD_COMMIT="' .. commit .. '"')
        end)
        add_installfiles("config/FERF.ini", { prefixdir = "F4SE/Plugins/FERF" })
        after_build(function (target)
            local output = path.join(os.scriptdir(), "data", "F4SE", "Plugins")
            os.mkdir(output)
            os.cp(target:targetfile(), output)
            local symbol = target:symbolfile()
            if symbol and os.isfile(symbol) then
                os.cp(symbol, output)
            end
            local configOutput = path.join(output, "FERF")
            os.mkdir(configOutput)
            os.cp(path.join(os.scriptdir(), "config", "FERF.ini"), configOutput)
        end)
end
