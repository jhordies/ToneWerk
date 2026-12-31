# ToneWerk Android

This directory contains the Android standalone build for ToneWerk.
It lives in the [`jhordies/ToneWerk`](https://github.com/jhordies/ToneWerk) fork. Upstream declined mobile
support ([Michi71/ToneWerk#77](https://github.com/Michi71/ToneWerk/issues/77)), so the fork is long-lived.

> **Unofficial build.** The Android build is made and supported by the
> [`jhordies/ToneWerk`](https://github.com/jhordies/ToneWerk) fork, not by Michi71, the author of ToneWerk.
> Report problems with it in the [fork's issues](https://github.com/jhordies/ToneWerk/issues), not upstream.
> It uses its own application ID, `eu.geekaboo.tonewerk`, and the app label, the about box and the
> release notes say that it is unofficial.

## Status

Working on:
- Pixel 7
- Samsung Galaxy S6 Lite tablet

## Getting the APK

Every push to `feature/android-standalone-build` triggers
[`build-android.yml`](../.github/workflows/build-android.yml) on
`jhordies/ToneWerk`. Download the latest artifact from the
[Actions tab](https://github.com/jhordies/ToneWerk/actions/workflows/build-android.yml).

Install via adb:
```sh
adb install -r ToneWerk-x.x.x-Android/app-release_-release.apk
```

Or transfer the APK to the device and open it (requires "Install unknown apps"
enabled for your file manager / browser in Android Settings → Apps).

## Building locally

Requires: Android Studio or the Android SDK command-line tools, NDK r28, JDK 21.

```sh
cd android
./gradlew assembleRelease
# APK: android/app/build/outputs/apk/release/app-release.apk
```

The hybrid banks (~38 MB) are compiled in at build time. The host tool
`tonewerk_embed_bank` must be built first:

```sh
cmake -B Builds/host -DTONEWERK_HOST_TOOL_ONLY=ON
cmake --build Builds/host
# Then pass to Gradle:
./gradlew assembleRelease -PembedBankExecutable=../Builds/host/engine/tools/tonewerk_embed_bank
```

## Features

- Full-screen standalone app (portrait and landscape)
- Settings gear button → JUCE audio/MIDI settings dialog
- Tap outside or press back to dismiss the dialog
- BLE MIDI auto-reconnects previously paired devices on startup
- Screen stays on while the app is running (`FLAG_KEEP_SCREEN_ON`)
- Foreground service keeps audio performance up when the app is backgrounded
  (shows a persistent notification — this is required by Android)

## Known limitations / todos

- **Stable release keystore** — CI currently generates a throwaway keystore on
  every run. This means installing an update requires uninstalling the old APK
  first (`adb uninstall eu.geekaboo.tonewerk`). Fix: generate a keystore once,
  store it as GitHub secrets (`ANDROID_KEYSTORE_BASE64`, `ANDROID_KEY_ALIAS`,
  `ANDROID_KEY_PASSWORD`, `ANDROID_STORE_PASSWORD`), and wire them into the
  workflow's signing block.

- **Distribution** — APK sideloading requires "Install unknown apps" on the
  device. Options to remove this friction:
  - **Google Play Store** — $25 one-time developer registration; Google
    re-signs with their own key after upload.
  - **F-Droid** — zero cost, open-source GPL apps qualify, users already have
    unknown sources enabled.

- **JUCE settings dialog close button** — back gesture and tap-outside overlay
  work; a dedicated close button inside the dialog is not yet implemented.

## iOS

See [`docs/PLAN_IOS.md`](../docs/PLAN_IOS.md) for the iOS/iPadOS release plan.
For a personal-device POC, a free Apple ID is sufficient — no paid developer
account needed. Open `Builds/ios/ToneWerk.xcodeproj` in Xcode, select your
personal team, and run directly to your iPad.
