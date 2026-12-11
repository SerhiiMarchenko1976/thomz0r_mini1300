#!/bin/sh
# Génère Src/Inc/build_timestamp.h (équivalent macOS/Linux de gen_timestamp.bat)
REV=$(git rev-parse --short HEAD 2>/dev/null || echo N/A)
cat > Src/Inc/build_timestamp.h <<H
#ifndef BUILD_TIMESTAMP
#define HGREV $REV
#define BUILD_TIMESTAMP "$(date -u '+%Y-%m-%d %H:%M') UT"
#define HGREVSTR(s) stringify_(s)
#define stringify_(s) #s
#endif
H
