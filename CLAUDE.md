# SWGB Modern

A compatibility mod for a closed-source 2001 game. We only have the engine's
executables, so addresses and engine behaviour in the code come from
disassembly. When a comment explains one, keep it: nothing else records it.

## Commands

- `./build.sh > build/log.txt 2>&1` builds the DLLs. Check its exit code before
  testing, because a failed build leaves no DLL or an old one.
- `py -3.15 tools/test/run.py quick` takes under a minute and needs no game.
- `py -3.15 tools/test/run.py changed` adds the game tests for the changed files;
  `run.py <name>` runs one, `run.py failed` repeats the last failures.
- `py -3.15 tools/test/run.py all` takes about 20 minutes, with several games at once.
  Some of them take over the mouse and screen: say so before starting it, or add
  `--free` to leave those out. The hidden ones run through `tools/test/agent.cpp`.

## Testing

- After a change, run `changed` once.
  Run `all` once at the end, or before a release. Check more when a bug is hard
  to reproduce or a fix touches the engine hooks.
- A fix for a reported bug needs a test that fails without it. `fog.py` and
  `hdtext.py` accept a folder with an older build's DLLs to show that.
- Look at a screenshot of anything visual before calling it fixed. Text and fog
  bugs have passed number-only checks before.
- Every release must be tested with Expanding Fronts too. `all` includes it, and
  fails when there is no copy in `../_test_ef/Game`.
- The GOG (old and new) and Steam versions are in `../swgb-versions`. They are the
  user's: read them, never start or change them. `versions.py` covers them in short;
  `run.py all --version=steam`, `gog-old` or `steam-real` runs the game tests as one
  of them. Do that after a change to how the game is started, recognized or patched.
- Settings interact (HD text, smooth fog, zoom, renderer, filter). Test a change
  to one with the others on and off.
- Fonts and fog are judged against the original game, so check how that looks
  before deciding that something is wrong.

## Boundaries

- Use only the test copies in `../Game` and `../_test_ef/Game`. The user also has
  a real installation that they play; reading it is fine, changing it is not.
- Tests stop when a game is already running. It is the user's, so leave it open.
- Multiplayer runs the same simulation on every PC. A change to its steps breaks
  network games, even if single player looks right. `tools/test/multiplayer.py`
  plays two copies against each other on this PC and compares their worlds.
- The repository is public. Keep user names, local user paths and e-mail
  addresses out of files, commits and release notes.
- Document what you learn, in the same change: how the game works in
  `docs/GameEngine.md`, what the mod does in the other pages of `docs/`. Give the
  addresses, and say what was only read from the code and not tried. No release
  goes out while a finding of its version is missing there.
- Commit locally when work is done. Push or release only when the user asks,
  because the launcher offers every release to players as an update.
- If you notice other work worth doing, list it at the end and leave it alone.
