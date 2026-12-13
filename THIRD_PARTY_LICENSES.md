# Third-Party Licenses & Notices

The source code and original Teenage Engineering-inspired vector UI iconography (`assets/icons/*.svg`, generated via `scripts/generate-te-icons-and-brands.py`) of **Omarchy Rocks (`omarchy-rocks`)** are licensed under the MIT License (see [LICENSE](LICENSE) and [NOTICE](NOTICE)).

This repository also builds on or bundles the following third-party open-source libraries, assets, and templates:

| Component | Location / Link | License | Upstream / Copyright |
| --- | --- | --- | --- |
| **OmarchyKit** (`Core`, `Dbus`, `Crypto`, `AgentMesh`, `PlatformGui`, `UI`) | Linked via `CMakeLists.txt` | MIT License | Nexartis, LLC / Tony Rose — https://github.com/Nexartis/omarchy-kit |
| **SQLCipher** | Dynamically linked (`libsqlcipher.so.0`) | BSD-3-Clause | Zetetic LLC — https://www.zetetic.net/sqlcipher/ |
| **OpenSSL** | Dynamically linked (`libcrypto`) | Apache-2.0 | The OpenSSL Project — https://www.openssl.org |
| **zlib** | Dynamically linked (`libz`) | zlib License | Jean-loup Gailly and Mark Adler — https://zlib.net |
| **Qt 6** (`Core`, `Gui`, `Network`, `Multimedia`, `Qml`, `Quick`, `QuickControls2`, `DBus`) | Dynamically linked | LGPL-3.0-only / GPL-3.0-only | The Qt Company Ltd. — https://www.qt.io |
| **Poppins Font Family** (6 weights) | `assets/fonts/Poppins-*.ttf` | SIL Open Font License 1.1 (`OFL-1.1`) | Indian Type Foundry — https://github.com/itfoundry/Poppins |
| **JetBrains Mono Font Family** (3 weights) | `assets/fonts/JetBrainsMono-*.ttf` | SIL Open Font License 1.1 (`OFL-1.1`) | JetBrains s.r.o. — https://github.com/JetBrains/JetBrainsMono |
| **Omarchy / Omacut App Starter Patterns** | `src/platform/{theme,translator}.*`, `bin/` | MIT License | David Heinemeier Hansson / Omarchy — https://omarchy.org |

## Brand Assets & Trademarks

The **Omarchy Rocks** and **AI Music Video Channel** names, desktop icon (`share/omarchy-rocks.svg`), Orbital Play Prism wordmarks and lunar flag (`assets/skins/aimvc-lunar/*`, `assets/brand/*`), and **Solunaria / Anunnaki Universe** skin artwork (`assets/skins/solunaria/*`) are brand and creative assets of Nexartis, LLC / Tony Rose. While the application source code, skin engine, and base UI icons are MIT-licensed for forks and derivative Omarchy desktop apps, forks should replace Nexartis, Omarchy Rocks, and Solunaria trademarks and bespoke hero artwork with their own identity.
