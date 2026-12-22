---
name: release
description: Publish a new version of SWGB Modern on GitHub. Use when the user asks to release, or names a version to release.
---

# Release

The launcher offers every GitHub release to players, so a release starts only
from the user's own request. If they gave no version number, propose one.

1. `git status` is clean and `main` contains `origin/main`. `run.py all` has
   passed on this code, with its Expanding Fronts part; if not, run it first.
   Without that part there is no release.
2. Set `<Version>` in `src/launcher/SWGBModern.csproj`, then run
   `./package.sh <version>`. It writes `dist/SWGBModern.exe`.
3. Search the exe, both DLLs in `build/out` and the diff since the last tag for
   the Windows user name, e-mail addresses, `C:\Users\` and GitHub tokens, as
   ASCII and as UTF-16. Any hit stops the release.
4. Run `python tools/test/run.py quick` on the packaged build.
5. Write the notes in a temporary file, in plain words for players: New, Fixed,
   Known limits. Say what was not tested. `gh release view` shows the last ones.
6. Commit as `Release <version>` with the repository's configured noreply
   address, tag `v<version>`, and push `main` and the tag.
7. `gh release create v<version> dist/SWGBModern.exe --verify-tag --title "SWGB Modern <version>" --notes-file <notes>`
8. Compare the asset's `digest` from `gh release view v<version> --json assets`
   with `sha256sum dist/SWGBModern.exe`.

A published version is not replaced or deleted unless the user asks for exactly
that: players may have it already. A mistake gets a new version.
