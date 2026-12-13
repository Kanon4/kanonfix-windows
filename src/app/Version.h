#pragma once

// Semantic Versioning 2.0.0 (https://semver.org): bump MAJOR for incompatible changes,
// MINOR for new features, PATCH for fixes only. Every change is recorded in CHANGELOG.md.
// This header is shared with the resource compiler, so it must stay preprocessor-only.

#define KANONFIX_VERSION_MAJOR 1
#define KANONFIX_VERSION_MINOR 5
#define KANONFIX_VERSION_PATCH 0
#define KANONFIX_VERSION_BUILD 0

#define KANONFIX_STRINGIFY_(value) #value
#define KANONFIX_STRINGIFY(value) KANONFIX_STRINGIFY_(value)

#define KANONFIX_VERSION_TEXT                                                                                              \
    KANONFIX_STRINGIFY(KANONFIX_VERSION_MAJOR) "." KANONFIX_STRINGIFY(KANONFIX_VERSION_MINOR) "." KANONFIX_STRINGIFY(      \
        KANONFIX_VERSION_PATCH)

#define KANONFIX_FILE_VERSION_TEXT KANONFIX_VERSION_TEXT "." KANONFIX_STRINGIFY(KANONFIX_VERSION_BUILD)

#define KANONFIX_PRODUCT_NAME "KanonFix"
#define KANONFIX_COPYRIGHT "Copyright (C) 2026 Kanon"
