# Third-party notices

Ethernauta is licensed under AGPL-3.0-or-later (see [LICENSE](LICENSE)).
Copyright (C) 2026 Ethernauta contributors.

## Components

| Component | Used for | Pin / source (from this repo) | License | Evidence |
|---|---|---|---|---|
| JUCE modules: the plugin links `juce_audio_utils` (`Source/plugin/CMakeLists.txt`) and so builds that module plus the ones it depends on, at least `juce_audio_processors`, `juce_audio_formats`, `juce_audio_devices`, `juce_audio_processors_headless`, `juce_gui_extra`, `juce_audio_basics`, `juce_events`, `juce_graphics`, `juce_gui_basics`, `juce_data_structures`, `juce_core` and `juce_audio_plugin_client`; the exact set follows JUCE's module metadata | Plugin build only (`ETHERNAUTA_BUILD_PLUGIN=ON`) | Version 9.0.0, commit `f8f8864172464b9adf9eba6101e1f784838d1597`, tarball from `github.com/juce-framework/JUCE` with SHA256 check (`cmake/JucePin.cmake`, root `CMakeLists.txt`). A local checkout at `ETHERNAUTA_JUCE_DIR` overrides the pin. | Dual: AGPLv3 or the commercial JUCE license. Ethernauta uses the AGPLv3 option. | JUCE `LICENSE.md`, and the `license: AGPLv3/Commercial` line, which is present in the main header of each of the 13 modules named in the first column (see the notes below for the JUCE version this was read from) |
| VST3 SDK (bundled in JUCE) | VST3 format | Bundled under `juce_audio_processors_headless/format_types/VST3_SDK` | MIT per JUCE `LICENSE.md` | JUCE `LICENSE.md`; its `LICENSE.txt` is Steinberg Media Technologies GmbH copyright. Not independently reviewed beyond that. |
| Other libraries bundled in JUCE (FLAC, Ogg Vorbis, libpng, jpeglib, SheenBidi, LunaSVG, CHOC, AudioUnitSDK, Oboe, ...) | Shipped inside JUCE; whether each is compiled into the plugin depends on the modules and platform | Inside the JUCE tarball | BSD, zlib, MIT, Apache-2.0, ISC, IJG as listed in JUCE `LICENSE.md` | JUCE `LICENSE.md` (third-party list). Which of them end up in a given binary: not verified. |
| AAX SDK, ASIO SDK (bundled in JUCE) | Not used (formats are VST3 + Standalone only) | n/a | Proprietary or GPLv3 per JUCE `LICENSE.md` | `Source/plugin/CMakeLists.txt` lists `FORMATS VST3 Standalone`; whether the ASIO code is compiled into Standalone on Windows: not verified |
| Catch2 | Tests only, not shipped | v3.8.1, commit `2b60af89e23d28eefc081bc930831ee9d45ea58b`, `github.com/catchorg/Catch2` via FetchContent (`tests/CMakeLists.txt`); `find_package(Catch2 3)` alternative | Boost Software License 1.0 | `build/_deps/catch2-src/LICENSE.txt` |
| pluginval v1.0.4 | CI validation only, not shipped | Release asset downloaded with a pinned SHA256 (`.github/workflows/ci.yml`) | Not verified | no local copy of its license |
| Steinberg VST3 SDK v3.8.1_build_84 (standalone, for its `validator` tool) | CI validation only, not shipped: pluginval runs the built `validator.exe` through `--vst3validator` | Git tag `v3.8.1_build_84`, commit `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`, `github.com/steinbergmedia/vst3sdk` cloned with its submodules (`.github/workflows/ci.yml`) | MIT (GitHub reports the repository license as MIT) | the license field reported by the GitHub API for the repository; its `LICENSE.txt` and the submodule licenses were not read |

Notes:

- The JUCE license evidence above was read from a local JUCE checkout that reports version 9.0.1, not from the pinned 9.0.0 commit. Re-check it against the pinned commit before the first release.
- Keeping this file current: whenever JUCE, Catch2, the pluginval version or the VST3 SDK tag is re-pinned, or a dependency is added (`cmake/JucePin.cmake`, `tests/CMakeLists.txt`, `.github/workflows/ci.yml`), update the matching row, including its version, commit and license.
- Standard compiler/OS runtimes and `Threads` are not listed.

## What AGPL-3.0-or-later means for binaries you distribute

- Offer the complete corresponding source (Ethernauta plus the JUCE version it was built with) to everyone who receives the binary, and, if users interact with it over a network, to those users too.
- Keep the copyright and license notices, ship the LICENSE file, and pass on this notices file.
- Anyone you give the binary to gets the same AGPL rights; you cannot add further restrictions.
- If you want to ship without these obligations, JUCE offers a commercial license; that is a separate decision.

This is a plain-language summary, not legal advice.
