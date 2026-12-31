# ToneWerk iOS

This directory contains the iOS standalone build for ToneWerk (Standalone + AUv3).
It lives in the [`jhordies/ToneWerk`](https://github.com/jhordies/ToneWerk) fork.
Upstream declined mobile support ([Michi71/ToneWerk#77](https://github.com/Michi71/ToneWerk/issues/77)),
so the fork is long-lived.

> **Unofficial build.** The iOS build is made and supported by the
> [`jhordies/ToneWerk`](https://github.com/jhordies/ToneWerk) fork, not by Michi71, the author of ToneWerk.
> Report problems with it in the [fork's issues](https://github.com/jhordies/ToneWerk/issues), not upstream.
> It uses its own bundle ID, `eu.geekaboo.ToneWerk`, and the app label, the about box and the
> release notes say that it is unofficial.

## Status

Not yet built on a device — CI build only.

## Building locally (Xcode, free Apple ID)

Requirements: macOS with Xcode and CMake ≥ 3.25.

```sh
git clone --recursive https://github.com/jhordies/ToneWerk.git
cd ToneWerk
cmake -B Builds/ios -G Xcode -S ios \
      -DCMAKE_SYSTEM_NAME=iOS \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
      -DCMAKE_OSX_ARCHITECTURES=arm64
open Builds/ios/ToneWerk.xcodeproj
```

In Xcode:
1. Select your device as the run destination.
2. Signing & Capabilities → select your Personal Team (free Apple ID).
3. Hit Run.
4. On first install: on the device go to Settings → General → VPN & Device Management and trust the developer certificate.

> Personal team certificates expire after 7 days. Re-run from Xcode to renew.

## CI

Every push to `main` and every pull request triggers
[`build-ios.yml`](../.github/workflows/build-ios.yml) on
`jhordies/ToneWerk`. The build is unsigned. Download the artifact from the
[Actions tab](https://github.com/jhordies/ToneWerk/actions/workflows/build-ios.yml).

Signed builds (TestFlight / App Store) require an Apple Developer account
($99/year) and repository secrets `IOS_CERTIFICATE_P12`,
`IOS_CERTIFICATE_PASSWORD`, `IOS_PROVISIONING_PROFILE` and
`IOS_PROFILE_SPECIFIER`. Without them the workflow builds and verifies
compilation but does not sign or export an IPA.
