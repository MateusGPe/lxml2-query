#pragma once

// Operating System Detection
#if defined(_WIN32) || defined(_WIN64) || defined(__WIN32__) || defined(__WINDOWS__)
    #define LXQ_OS_WINDOWS 1
#elif defined(__APPLE__) && defined(__MACH__)
    #define LXQ_OS_MACOS 1
#elif defined(__linux__) || defined(__linux) || defined(linux)
    #define LXQ_OS_LINUX 1
#else
    #define LXQ_OS_OTHER 1
#endif

// Compiler Detection
#if defined(_MSC_VER)
    #define LXQ_COMPILER_MSVC 1
#elif defined(__clang__)
    #define LXQ_COMPILER_CLANG 1
#elif defined(__GNUC__) || defined(__GNUG__)
    #define LXQ_COMPILER_GCC 1
#else
    #define LXQ_COMPILER_OTHER 1
#endif

// Symbol Export / Visibility Macros
#if defined(LXQ_STATIC_DEFINE) || defined(LXML2_QUERY_STATIC_DEFINE)
    #define LXQ_API
#elif defined(LXQ_OS_WINDOWS)
    #if defined(lxml2_query_EXPORTS) || defined(LXML2_QUERY_EXPORTS) || defined(BUILDING_LXML2_QUERY)
        #define LXQ_API __declspec(dllexport)
    #else
        #define LXQ_API __declspec(dllimport)
    #endif
#elif defined(LXQ_COMPILER_GCC) || defined(LXQ_COMPILER_CLANG)
    #define LXQ_API __attribute__((visibility("default")))
#else
    #define LXQ_API
#endif

#define LXML2_QUERY_API LXQ_API

// MSVC Compiler specific warning suppressions for DLL interfaces
#if defined(LXQ_COMPILER_MSVC)
    #pragma warning(push)
    #pragma warning(disable: 4251) // STL member needs to have dll-interface
    #pragma warning(disable: 4275) // non dll-interface class used as base for dll-interface class
#endif
