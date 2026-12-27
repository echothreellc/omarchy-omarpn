# OmaRPN on macOS, Windows, and iOS

**Design proposal · Not implemented.** [Roadmap](../../ROADMAP.md#cross-platform-support) · [All proposals](README.md)

The [terminal container proposal](TERMINAL_CONTAINERS.md) covers Docker-based CLI and TUI distribution on macOS and Windows independently of these native ports.

**Omarchy is OmaRPN’s primary platform.** Its desktop experience guides the design of the shared interface. If another platform needs different behavior, implement it in that port.

Preserve live Omarchy theme and language changes, launcher integration, keyboard and touch controls, and the compact floating window that respects manual tiling. Continue building and testing native Arch packages for x86-64 and ARM64.

Among potential ports, evaluate macOS first, then Windows, then iOS. Keep one repository, one version number, one numerical accuracy standard, and a shared release process.

The [calculator engine](../../src/backend.h) already accepts key presses and returns display snapshots. The [headless CLI](../../src/cli.cpp) demonstrates that the engine can run independently of the desktop. [Qt supports all three target platforms](https://doc.qt.io/qt-6/supported-platforms.html). The first question to settle is how to build and package Qt, MPFR, and GMP for each target.

## Estimated effort

| Platform | Difficulty | Working prototype | Polished release |
| --- | --- | --- | --- |
| macOS | Easy | 1–2 days | 3–5 days |
| Windows | Easy to moderate | 1–3 days | 4–7 days |
| iOS | Moderate | 3–5 days | 2–3 weeks |

These are preliminary engineering estimates for one developer with access to the target hardware, toolchains, and signing accounts. The release estimates include the prototype. They assume the existing QML interface remains viable and exclude external review and account approval delays. Revisit them after the first native builds.

A prototype should launch, calculate, and pass core numerical tests. A release should also install on a clean device, restore a session, respect platform settings, and pass automated tests on the target platform.

## What we expect to reuse

| Component | Estimated reuse | Work to verify |
| --- | --- | --- |
| Calculator engine and MPFR arithmetic | Nearly 100% | Build the math libraries and compare full-precision results across targets. |
| Stack, memory, and keypad mappings | 100% | Preserve operand order, shifts, undo, and saved sessions. |
| Translations | 100% | Select the language and number format from system preferences. |
| Numerical tests | Nearly 100% | Separate portable tests from Hyprland and desktop fixtures. |
| Qt Quick interface | 90–95% | Adapt shortcuts, sizing, touch targets, and mobile layouts. |
| Omarchy integration | Platform-specific | Keep the existing Linux implementation and supply native alternatives elsewhere. |

These percentages express design expectations. No port has been measured yet.

## Architecture

```mermaid
flowchart TD
    UI["Shared Qt Quick keypad and stack"] <--> View["CalculatorView"]
    View <--> Core["omarpn_core · C++ / Qt Core / MPFR / GMP"]
    CLI["Headless CLI and numerical tests"] --> Core
    UI <--> Host["Platform services"]
    Host --> Linux["Omarchy and Hyprland"]
    Host --> Mac["macOS"]
    Host --> Win["Windows"]
    Host --> Mobile["iOS"]
```

Keep arithmetic and calculator state in the engine. Keep the keypad and stack in [Main.qml](../../src/Main.qml). Give the UI a small platform interface for appearance, language, clipboard access, window behavior, and application lifecycle. Supply a platform implementation at startup.

The first refactor touches four areas.

1. **Build configuration.** In [CMakeLists.txt](../../CMakeLists.txt), make D-Bus, Linux installation paths, desktop files, and compiler flags conditional. Support toolchain-specific MPFR and GMP discovery alongside the current pkg-config setup. Build the CLI and desktop tests independently of the mobile application.
2. **Desktop integration.** Isolate [Omarchy theme discovery](../../src/theme.cpp) and [Hyprland floating requests](../../src/floating.cpp). Other platforms should follow system light and dark appearances and use their own window management. Preserve manual tiling on Omarchy.
3. **Language and persistence.** Keep the [translation catalogs](../../src/i18n/) and adapt [language detection](../../src/translator.cpp). Extend the [current exit-time save](../../src/main.cpp) to checkpoint when the app enters the background. Verify recovery after suspension and termination.
4. **Tests.** Split [portable engine tests](../../tests/omarpn_tests.cpp) from Linux integration tests. Run the same reference calculations on each architecture, including cancellation, large integers, angle boundaries, and base conversions. Compare stored values before display rounding.

## Platform plans

### macOS

Start here to validate the shared desktop UI and Apple build tools. Build a native `.app` bundle for Apple Silicon and Intel, subject to the selected Qt and deployment targets. Follow system appearance, use Command for standard shortcuts, and test clipboard behavior and session restoration. Bundle dependencies, sign and notarize the app, and distribute a DMG. Test on a Mac without a development environment.

### Windows

Build a native `.exe` and choose a consistent compiler toolchain for Qt, MPFR, and GMP. Bundle the required DLLs, QML modules, platform plugins, and runtime libraries. Test system appearance, keyboard shortcuts, display scaling, and locale changes. Start with a portable ZIP and evaluate an installer and code signing for wider distribution.

### iOS

Prototype the existing portrait layout on an iPhone first. Build MPFR and GMP for devices and simulators with the [Qt for iOS and Xcode toolchain](https://doc.qt.io/qt-6/ios.html). Check safe areas, screen sizes, rotation, touch targets, and conflicts between system gestures and stack swipes. Evaluate optional haptic feedback. Verify that backgrounding preserves the stack and unfinished entry.

Plan for provisioning, signing, device tests, and App Store review. Review [Qt licensing obligations](https://www.qt.io/development/open-source-lgpl-obligations) and the licenses of the exact MPFR and GMP builds against the intended linking and distribution model before committing to a store release.

Keep QML for the initial port. If device testing reveals usability or accessibility problems that justify a separate UI, evaluate SwiftUI with a small bridge to the same C++ engine. Include the additional maintenance and testing cost in that decision.

## Delivery sequence

1. Extract platform services and keep both existing Arch Linux jobs green.
2. Add macOS and Windows builds to GitHub Actions. Prove dependency packaging and numerical parity on each native runner.
3. Add verified desktop downloads and checksums to the existing [release process](../development/DEVELOPMENT.md#packaging-and-releases). Keep signing credentials restricted to release jobs.
4. Build the iOS prototype, test it on physical devices, and decide on distribution after the licensing and lifecycle checks.
5. Consider Android as a follow-up using the mobile layout and engine work.

The [MCP proposal](MCP.md) is independent of these ports. Its TCP listener, credential storage and access controls would need a separate platform review before being offered outside Linux.
