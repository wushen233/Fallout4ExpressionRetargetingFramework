#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>
#include <REX/REX.h>

#include <windows.h>

#ifdef ERROR
#    undef ERROR
#endif

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

using namespace std::literals;
