# iOS / iPadOS Release Plan

## Goal

Ship ToneWerk as an iOS Standalone app (+ embedded AUv3) for iPad and iPhone,
built via GitHub Actions CI and distributed via TestFlight / App Store.

## Why it is easier than Android

JUCE 9 CMake has first-class iOS support: `juce_add_plugin` with
`CMAKE_SYSTEM_NAME=iOS` generates a full Xcode project including the embedded
AUv3 `.appex`. The `cmake/PamplejuceIOS.cmake` helpers are already present in
the repo. No Projucer-style manual source listing is needed.

---

## 1 — CMakeLists.txt changes (root file only)

### 1a. iOS deployment target guard

```cmake
# Before the existing set(CMAKE_OSX_DEPLOYMENT_TARGET …):
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)
endif()
```

`PamplejuceMacOS.cmake` already sets iOS deployment target to 15.0 when
`CMAKE_SYSTEM_NAME=iOS`; the unconditional `FORCE` override must be guarded.

### 1b. Include PamplejuceIOS and replace add_subdirectory(JUCE)

```cmake
include(PamplejuceIOS)   # after include(PamplejuceMacOS)

# Replace:  add_subdirectory(JUCE)
# With:
pamplejuce_add_juce(JUCE)
```

`pamplejuce_add_juce` prevents the iOS deployment target from leaking into
JUCE's host-side `juceaide` build (a known Pamplejuce bug).

### 1c. iOS format guard

```cmake
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(FORMATS Standalone AUv3)
else()
    set(FORMATS Standalone AU VST3)
    if(UNIX AND NOT APPLE)
        list(APPEND FORMATS LV2)
    endif()
endif()
```

VST3, CLAP and LV2 do not exist on iOS.

### 1d. CLAP guard

```cmake
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_subdirectory(modules/clap-juce-extensions EXCLUDE_FROM_ALL)
    …
    clap_juce_extensions_plugin(TARGET "${PROJECT_NAME}" …)
endif()
```

### 1e. iOS options in juce_add_plugin + COPY_PLUGIN_AFTER_BUILD guard

```cmake
set(IOS_OPTIONS)
pamplejuce_ios_plugin_options(IOS_OPTIONS EXEMPT_ENCRYPTION_ONLY)

juce_add_plugin("${PROJECT_NAME}"
    …
    COPY_PLUGIN_AFTER_BUILD $<IF:$<STREQUAL:${CMAKE_SYSTEM_NAME},iOS>,FALSE,TRUE>
    …
    ${IOS_OPTIONS})

pamplejuce_ios_auv3_bundle_id("${PROJECT_NAME}" "${BUNDLE_ID}.auvplugin")
pamplejuce_ios_archive_settings("${PROJECT_NAME}")
```

`COPY_PLUGIN_AFTER_BUILD TRUE` fails on iOS (no plugin folder); guard it.
`pamplejuce_ios_auv3_bundle_id` and `pamplejuce_ios_archive_settings` are
no-ops on non-iOS.

### 1f. Bluetooth MIDI plist entry

```cmake
pamplejuce_ios_plugin_options(IOS_OPTIONS
    EXEMPT_ENCRYPTION_ONLY
    BLUETOOTH_TEXT "ToneWerk uses Bluetooth for wireless MIDI keyboards.")
```

Required for App Store review when `NSBluetoothAlwaysUsageDescription` is
declared. `PamplejuceIOS.cmake` injects this key into the Info.plist.

---

## 2 — UI: screen-fill on iOS

The editor already has the `#if JUCE_ANDROID` screen-fill guard. Add a matching
iOS block in `source/PluginEditor.cpp`:

```cpp
#elif JUCE_IOS
    setResizable (true, true);
    canvas_.setBounds (0, 0, tw::Canvas::kWidth, tw::Canvas::kHeight);
    setSize (tw::Canvas::kWidth, tw::Canvas::kHeight);
```

JUCE's `StandaloneFilterWindow` calls `setFullScreen(true)` on iOS the same way
it does on Android; removing the constrainer is enough.

---

## 3 — Settings button overlay on iOS

`ToneWerkActivity.java` is Android-only. For iOS, the settings gear button and
the dismiss overlay need an Objective-C++ equivalent, OR the JUCE standalone
options dialog is accessible via the iOS title bar (JUCE shows a "…" button on
iOS by default). Evaluate at build time — may require no code at all.

---

## 4 — CI workflow: `.github/workflows/build-ios.yml`

Pattern: mirror the existing `build.yml` macOS job. The repo is public so
`macos-15` GitHub-hosted runners are free — no cost concern. The host bank
embedding tool does **not** need a separate build step on macOS: it compiles
natively as part of the normal CMake build (the cross-compilation problem only
exists on Linux for Android).

```yaml
name: Build iOS
on:
  workflow_dispatch:
  push:
    branches: [main, feature/ios-standalone-build]
    tags: ['v*']
  pull_request:

concurrency:
  group: ${{ github.workflow }}-${{ github.ref }}
  cancel-in-progress: true

jobs:
  build-ios:
    name: iOS
    runs-on: macos-15
    steps:
      - uses: actions/checkout@v4
        with: { submodules: recursive }

      - uses: mozilla-actions/sccache-action@v0.0.9

      - name: Configure
        run: |
          cmake -B Builds/ios -G Xcode \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
            -DCMAKE_OSX_ARCHITECTURES=arm64 \
            -DTONEWERK_LTO=${{ startsWith(github.ref, 'refs/tags/v') && 'ON' || 'OFF' }} \
            -DCMAKE_C_COMPILER_LAUNCHER=sccache \
            -DCMAKE_CXX_COMPILER_LAUNCHER=sccache

      - name: Set up signing
        if: startsWith(github.ref, 'refs/tags/v') || github.event_name == 'workflow_dispatch'
        env:
          IOS_CERTIFICATE_P12: ${{ secrets.IOS_CERTIFICATE_P12 }}
          IOS_CERTIFICATE_PASSWORD: ${{ secrets.IOS_CERTIFICATE_PASSWORD }}
          IOS_PROVISIONING_PROFILE: ${{ secrets.IOS_PROVISIONING_PROFILE }}
        run: |
          if [ -z "$IOS_CERTIFICATE_P12" ]; then
            echo "::notice::No signing secrets — build only, no archive."
            exit 0
          fi
          keychain="$RUNNER_TEMP/signing.keychain-db"
          password=$(uuidgen)
          security create-keychain -p "$password" "$keychain"
          security set-keychain-settings -lut 21600 "$keychain"
          security unlock-keychain -p "$password" "$keychain"
          printf '%s' "$IOS_CERTIFICATE_P12" | base64 --decode > "$RUNNER_TEMP/cert.p12"
          security import "$RUNNER_TEMP/cert.p12" -k "$keychain" -P "$IOS_CERTIFICATE_PASSWORD" -T /usr/bin/codesign
          rm "$RUNNER_TEMP/cert.p12"
          security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$password" "$keychain" > /dev/null
          security list-keychains -d user -s "$keychain" $(security list-keychains -d user | tr -d '"')
          mkdir -p ~/Library/MobileDevice/Provisioning\ Profiles
          printf '%s' "$IOS_PROVISIONING_PROFILE" | base64 --decode \
            > ~/Library/MobileDevice/Provisioning\ Profiles/ToneWerk.mobileprovision

      - name: Build / Archive
        run: |
          if security find-identity -v -p codesigning "$RUNNER_TEMP/signing.keychain-db" 2>/dev/null | grep -q "Apple Distribution"; then
            xcodebuild -project Builds/ios/ToneWerk.xcodeproj \
              -scheme "ToneWerk - Standalone Plugin" \
              -configuration Release -sdk iphoneos \
              CODE_SIGN_IDENTITY="Apple Distribution" \
              PROVISIONING_PROFILE_SPECIFIER="${{ secrets.IOS_PROFILE_SPECIFIER }}" \
              archive -archivePath Builds/ios/ToneWerk.xcarchive
          else
            xcodebuild -project Builds/ios/ToneWerk.xcodeproj \
              -scheme "ToneWerk - Standalone Plugin" \
              -configuration Release -sdk iphoneos \
              CODE_SIGN_IDENTITY=- build
          fi

      - name: Export IPA
        if: startsWith(github.ref, 'refs/tags/v') || github.event_name == 'workflow_dispatch'
        run: |
          xcodebuild -exportArchive \
            -archivePath Builds/ios/ToneWerk.xcarchive \
            -exportPath Builds/ios/export \
            -exportOptionsPlist packaging/ios-export-options.plist

      - name: Read version
        run: echo "VERSION=$(cat VERSION)" >> $GITHUB_ENV

      - uses: actions/upload-artifact@v4
        with:
          name: ToneWerk-${{ env.VERSION }}-iOS
          path: Builds/ios/export/ToneWerk.ipa
          if-no-files-found: warn

      - name: Remove signing keychain
        if: always()
        run: security delete-keychain "$RUNNER_TEMP/signing.keychain-db" 2>/dev/null || true
```

**Secrets needed** (same pattern as existing macOS signing in `build.yml`):
- `IOS_CERTIFICATE_P12` — Apple Distribution certificate (base64)
- `IOS_CERTIFICATE_PASSWORD`
- `IOS_PROVISIONING_PROFILE` — `.mobileprovision` (base64)
- `IOS_PROFILE_SPECIFIER` — profile name string

---

## 5 — `packaging/ios-export-options.plist`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" …>
<plist version="1.0"><dict>
  <key>method</key><string>app-store-connect</string>
  <key>teamID</key><string>XXXXXXXXXX</string>
  <key>uploadBitcode</key><false/>
  <key>compileBitcode</key><false/>
</dict></plist>
```

---

## 6 — Work sequence

### Phase A — POC: run on personal iPad from a Mac (free Apple ID, no cost)

1. `CMakeLists.txt` changes (§1a–f) — apply all six guards
2. UI screen-fill guard for iOS (§2)
3. Configure for iOS (the host bank tool builds automatically as part of this):
   ```sh
   cmake -B Builds/ios -G Xcode \
         -DCMAKE_SYSTEM_NAME=iOS \
         -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
         -DCMAKE_OSX_ARCHITECTURES=arm64
   ```
4. Open in Xcode:
   ```sh
   open Builds/ios/ToneWerk.xcodeproj
   ```
5. In Xcode → Signing & Capabilities → select **Personal Team** (free Apple ID)
6. Plug in iPad, select it as the run destination, hit **Run**
7. On first run: iPad → Settings → General → VPN & Device Management → trust the developer certificate
8. Assess settings button — check if JUCE's default iOS title bar suffices (§3)

> **7-day expiry**: personal team certificates expire after 7 days; re-run from
> Xcode to renew. Good enough for a POC.

---

### Phase B — Proper distribution (CI + TestFlight / App Store)

1. Enroll in the **Apple Developer Program** ($99/year)
2. In [developer.apple.com](https://developer.apple.com):
   - Create an **App ID**: `de.michi71.tonewerk` (or fork equivalent)
   - Create an **App Store Distribution Certificate** and export as `.p12`
   - Create a **Distribution Provisioning Profile** for the App ID
3. `packaging/ios-export-options.plist` (§5) — fill in real `teamID`
4. `.github/workflows/build-ios.yml` (§4)
5. Add secrets to `jhordies/ToneWerk` repository settings:
   - `IOS_CERTIFICATE_P12` — `base64 -w0 certificate.p12`
   - `IOS_CERTIFICATE_PASSWORD`
   - `IOS_PROVISIONING_PROFILE` — `base64 -w0 profile.mobileprovision`
   - `IOS_PROFILE_SPECIFIER` — profile name string
6. Push → CI builds IPA → download artifact → upload to **App Store Connect**
   → distribute via **TestFlight** (beta) or **App Store** (public)
7. Merge iOS work into `main` on fork, open PR to `Michi71/ToneWerk`

---

## Notes

- **Effort**: ~2 days assuming a macOS machine with Xcode is available for local
  verification (Phase A). CI iteration is free — the repo is public so
  `macos-15` GitHub-hosted runners have no cost.
- **No engine changes needed.** The engines are platform-agnostic C++17.
- **No host bank tool cross-compilation problem.** On macOS the tool builds
  natively as part of the normal CMake configure — no separate build step needed
  (unlike Android where it must run on x86-64 Linux before cross-compiling).
- **BLE MIDI on iOS**: JUCE 9 handles it automatically via CoreBluetooth;
  `AudioDeviceSelectorComponent` shows a Bluetooth button. No Java layer needed.
- **Parameter IDs and preset compatibility**: fully preserved — iOS and macOS
  share the same `AudioUnitParameters` namespace via AUv3.
