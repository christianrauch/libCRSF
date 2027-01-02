#pragma once

/// Marks the functions that the shared library exports. All others are hidden.
#ifdef _WIN32
#ifdef CRSF_BUILDING_LIBRARY
#define CRSF_PUBLIC __declspec(dllexport)
#else
#define CRSF_PUBLIC __declspec(dllimport)
#endif
#else
#define CRSF_PUBLIC __attribute__((visibility("default")))
#endif
