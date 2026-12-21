<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/logo-dark.png">
  <img src="docs/branding/logo-light.png" alt="Mortoize AzerothCore Playerbot" width="720">
</picture>

# AzerothCore Playerbot

**Own Playerbot core and native module integration.**

[![WotLK](https://img.shields.io/badge/WotLK-3.3.5a-d7b56d)](docs/README.md)
[![Release](https://img.shields.io/github/v/release/mortoize/azerothcore-wotlk?include_prereleases&label=release)](https://github.com/mortoize/azerothcore-wotlk/releases)
[![Issues](https://img.shields.io/github/issues/mortoize/azerothcore-wotlk)](https://github.com/mortoize/azerothcore-wotlk/issues)
[![Support](https://img.shields.io/badge/Buy_Me_a_Coffee-support-76b8e7)](https://buymeacoffee.com/mortoize)

[Documentation](docs/README.md) · [Releases](https://github.com/mortoize/azerothcore-wotlk/releases) · [Changelog](CHANGELOG.md) · [Support](SUPPORT.md)

</div>

## Features

- Playerbot-compatible core with shared native feature access and administration.
- Coordinated character/account writers, transaction guards and personal lockout integration.

## Quick start

Use the paired source set from **mortoize/wotlk-deployment**. Review the current guide and configuration before enabling the component.

[mortoize](doc/mortoize) · [doc](doc) · [README.md](apps/test-framework/README.md)

The supported complete build targets Linux/amd64 and original WoW 3.3.5a. Module availability in the binary
and runtime enablement are separate; review each component's configuration and migration guide.

## Maintenance and validation

Independently maintained by **Mortoize**. [Maintenance policy](MAINTENANCE.md) defines own-base integration,
upstream tracking and the complete Deployment verification gate. Upstream PRs are forbidden.
Release status and acceptance limits are recorded with each version. The release badge reports GitHub metadata,
not an unexecuted CI or game-client test. [Contributing](CONTRIBUTING.md) explains the checks.

<details>
<summary>For developers</summary>

Native sources and existing tests remain in their component directories. Shared policy/artwork checks run with
`python3 scripts/check_repository.py`. Full companion compilation and Docker validation run through WotLK Deployment.
See [documentation](docs/README.md), [changelog](CHANGELOG.md) and [visual identity](docs/branding/README.md).

</details>

## Credits and support

Derived from [mod-playerbots/azerothcore-wotlk](https://github.com/mod-playerbots/azerothcore-wotlk); its authors and earlier project lineage retain their credits. See [credits](CREDITS.md) and the original licence files in this repository.
Report reproducible problems through [own Issues](https://github.com/mortoize/azerothcore-wotlk/issues); follow [security reporting](SECURITY.md) for sensitive data.
[Buy Me a Coffee](https://buymeacoffee.com/mortoize) supports development; donations are optional.
