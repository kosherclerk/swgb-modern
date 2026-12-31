# Contributing

Please follow the [code of conduct](CODE_OF_CONDUCT.md).

## Reporting a bug

Look at [Troubleshooting](docs/Troubleshooting.md) first. If that doesn't help, use the [bug report form](https://github.com/kosherclerk/swgb-modern/issues/new/choose). Report security problems [privately](SECURITY.md).

## Changing the code

For anything larger than a small fix, open an issue first, so you don't spend time on something that doesn't fit the project.

[Building and testing](docs/Development.md) explains how to set everything up. [How the mod works](docs/HowItWorks.md) describes the features, and [How the original game works](docs/GameEngine.md) what we know about the engine.

A few rules:

- **No game files.** Don't add files from the game or from other mods, not even for tests.
- **Multiplayer must stay in sync.** Every PC in a network game runs the same simulation. Don't change its steps, even if single player looks right.
- **Keep comments that explain addresses.** The game's source code isn't available, so these comments are the only record of what was found in it.
- **The README exists in seven languages.** If you change `README.md`, change the other `README.*.md` files too. All other documents are in English only.
- **Don't include personal data.** Logs and crash dumps can contain your user name.

## Before you open a pull request

1. Run `py -3.15 tools/test/run.py quick`. It takes less than a minute and doesn't need the game.
2. If you own the game, also run `py -3.15 tools/test/run.py changed`. Some of the tests take over your mouse and screen.
3. If you fixed a bug, add a test that fails without the fix, if you can.
4. If the picture changes, add screenshots from before and after.

By contributing, you agree that your work is published under the project's [MIT License](LICENSE).
