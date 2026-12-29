---
name: release
description: Publish a new version of SWGB Modern on GitHub. Use when the user asks to release, or names a version to release.
---

# Release

The launcher offers every GitHub release to players, so a release starts only
from the user's own request. If they gave no version number, propose one. A small
fix for a release may have a fourth number, like 2.1.5.1. Only launchers from
2.1.5 on offer it: older ones compare three numbers.

1. `git status` is clean and `main` contains `origin/main`. `run.py all` has
   passed on this code, with its Expanding Fronts part; if not, run it first.
   Without that part there is no release.
2. Set `<Version>` in `src/launcher/SWGBModern.csproj`, commit as
   `Release <version>` with the repository's configured noreply address, and push
   `main`. Wait until the Checks workflow has passed for that commit: a pushed
   version tag can't be moved or deleted.
3. Write the notes in a temporary file, in plain words for players: New, Fixed,
   Known limits. Say what was not tested. `gh release view` shows the last ones.
4. Tag `v<version>` and push the tag. The Release workflow builds it on GitHub,
   signs its origin and leaves a draft release. Players can't see a draft.
5. Download the draft's two files, `SWGBModern.exe` and `SWGBModern-linux-x64`, into
   an empty folder (`gh release download v<version>`) and check those very files,
   not a local build:
   - `gh attestation verify <file> --repo kosherclerk/swgb-modern`
   - `py -3.15 tools/check_personal.py <file>`
   - Get the DLLs in it with `gh run download <run id> -n package`, copy them to
     `build/out` and run `py -3.15 tools/test/run.py quick` and `run.py camera hdtext`.
   - The draft's third file, `ddraw-v<version>.map.gz`, names the functions in crash
     dumps of this version. Unpack it and run `check_personal.py` on it too.
   - `sha256sum -c SHA256SUMS` in the folder of the downloaded files. The launcher needs
     this file for updates where GitHub's API doesn't answer.
6. Publish: `gh release edit v<version> --draft=false --latest --notes-file <notes>`
7. Compare each asset's `digest` from `gh release view v<version> --json assets`
   with the `sha256sum` of the files checked in step 5.
8. Wait for the Published release workflow, which downloads and starts the file.

Releases are locked on GitHub: once published, the file and the tag of a version
can't be changed, so check the draft before step 6. A mistake gets a new version.
Don't delete a published version unless the user asks for exactly that.
