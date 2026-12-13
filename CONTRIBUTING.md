# Contributing to DLUMA

Bug fixes, improvements, features, tests, examples, and documentation are welcome, no matter how small. Human-written, AI-assisted, and AI-generated contributions are equally welcome. The same review standards apply either way: understand the change, check its behavior, and make sure you can share everything you submit.

Build DLUMA using [the source-build instructions](docs/BUILDING.md), then keep your change focused on the behavior you want to improve.

## Reporting an issue

Include the DLUMA version, whether you were using Player or Developer Tools, the steps that reproduce the problem, and the installed mods involved. Attach the relevant log excerpt or crash report after removing personal paths and account information. A short reproduction project is helpful when you can share it.

## Making a change

- Match the surrounding code and keep unrelated changes out of the pull request.
- Keep generated API files in sync by changing the catalog or generator and running `python tools/generate_api.py`.
- Preserve package identities and API record layouts unless the change explicitly requires a versioned migration.
- Put installation paths and other local settings in ignored configuration. Use portable sample data in public code and examples.
- Include only artwork, audio, source, and dependencies that may be redistributed.
- Use clear, direct wording in menus and documentation. Explain the effect of a setting and when it applies.

Build the affected components and run the existing core checks relevant to the change. UI changes should be checked in the menu with mouse, keyboard, and controller where applicable. Add a test when it protects core behavior; avoid tests that depend on exact prose, private fixtures, or a developer's machine.

## Keep the documentation current

Update the relevant docs in the same pull request as a user-facing change. Put setup and settings in [Using DLUMA](docs/USING_DLUMA.md), authoring workflows in the [modding guide](docs/MODDING.md), and API behavior and support status in the [API reference](docs/api/1.0/README.md) and its capability matrix. Update the [changelog](CHANGELOG.md) for user-visible fixes and features. Keep the README as the starting point; link to detailed guides rather than duplicating them.

State which hosts and paths you actually tested. Label an offline result as offline, and don't document a draft feature as supported.

## Pull requests

Describe the problem, what the change does, and how you checked it. Mention any required restart, package migration, or supported-game-build change. Screenshots are useful for menu changes.

Contributions to project-owned source and examples are made under the repository's MIT license. Keep existing third-party notices with their files.
