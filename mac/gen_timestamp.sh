#!/bin/sh
# Génère Src/Inc/build_timestamp.h (équivalent macOS/Linux de gen_timestamp.bat)
REV=$(git rev-parse --short HEAD 2>/dev/null || echo N/A)
# 2.4.2 : commit shown in Settings > Info, "+" when the source had uncommitted changes
DIRTY=$(git status --porcelain --untracked-files=no -- Src 2>/dev/null | grep -q . && echo +)
cat > Src/Inc/build_timestamp.h <<H
#ifndef BUILD_TIMESTAMP
#define HGREV $REV
#define HGREV_STR "$REV$DIRTY"
#define BUILD_TIMESTAMP "$(date -u '+%Y-%m-%d %H:%M') UT"
#define HGREVSTR(s) stringify_(s)
#define stringify_(s) #s
#endif
H
