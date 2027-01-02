#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 jhordies
#
# Upload iOS signing secrets to GitHub Actions for jhordies/ToneWerk.
#
# Run this on the Mac whenever the Apple Development certificate or provisioning
# profiles are renewed (free Apple ID: every 7 days; paid account: yearly).
#
# Prerequisites:
#   - gh CLI authenticated: gh auth login
#   - Xcode has registered devices and created provisioning profiles for:
#       eu.geekaboo.ToneWerk          (app)
#       eu.geekaboo.ToneWerk.auvplugin (AUv3 extension)
#   - The Apple Development certificate is in the login keychain
#
# Usage:
#   cd ios && bash setup-secrets.sh
#   cd ios && bash setup-secrets.sh --cert-name "Apple Development: you@example.com (XXXXXXXXXX)"

set -euo pipefail

REPO="jhordies/ToneWerk"
TEAM_ID="38WFK3S4JB"
BUNDLE_ID="eu.geekaboo.ToneWerk"
BUNDLE_ID_AUV3="eu.geekaboo.ToneWerk.auvplugin"

# ── Parse args ────────────────────────────────────────────────────────────────
CERT_NAME=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --cert-name) CERT_NAME="$2"; shift 2 ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
done

# ── Find certificate ──────────────────────────────────────────────────────────
if [[ -z "$CERT_NAME" ]]; then
    CERT_NAME=$(security find-identity -v -p codesigning \
        | grep "Apple Development" \
        | head -1 \
        | sed 's/.*"\(.*\)"/\1/')
fi

if [[ -z "$CERT_NAME" ]]; then
    echo "No Apple Development certificate found in keychain." >&2
    echo "Open Xcode → Preferences → Accounts and sign in to register one." >&2
    exit 1
fi
echo "Using certificate: $CERT_NAME"

# ── Export certificate as p12 ─────────────────────────────────────────────────
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

CERT_P12="$TMPDIR/cert.p12"
CERT_PASSWORD=$(uuidgen)

# Export from keychain — prompts for keychain password if locked
security export \
    -t identities \
    -f pkcs12 \
    -k ~/Library/Keychains/login.keychain-db \
    -P "$CERT_PASSWORD" \
    -o "$CERT_P12"

# ── Find provisioning profiles ────────────────────────────────────────────────
PP_DIR=~/Library/MobileDevice/Provisioning\ Profiles

find_profile() {
    local bundle_id="$1"
    # Search all .mobileprovision files for the matching bundle ID
    for f in "$PP_DIR"/*.mobileprovision; do
        [[ -f "$f" ]] || continue
        local app_id
        app_id=$(security cms -D -i "$f" 2>/dev/null \
            | /usr/libexec/PlistBuddy -c "Print :Entitlements:application-identifier" /dev/stdin 2>/dev/null \
            | sed "s/^[^.]*\.//" || true)
        if [[ "$app_id" == "$bundle_id" ]]; then
            echo "$f"
            return
        fi
    done
}

PROFILE=$(find_profile "$BUNDLE_ID")
PROFILE_AUV3=$(find_profile "$BUNDLE_ID_AUV3")

if [[ -z "$PROFILE" ]]; then
    echo "Provisioning profile for $BUNDLE_ID not found." >&2
    echo "Open Xcode, build the project for a device, then re-run this script." >&2
    exit 1
fi
if [[ -z "$PROFILE_AUV3" ]]; then
    echo "Provisioning profile for $BUNDLE_ID_AUV3 not found." >&2
    echo "Open Xcode, build the project for a device, then re-run this script." >&2
    exit 1
fi

echo "Profile (app):  $PROFILE"
echo "Profile (AUv3): $PROFILE_AUV3"

# Extract profile specifier names (used for display only)
profile_name() {
    security cms -D -i "$1" 2>/dev/null \
        | /usr/libexec/PlistBuddy -c "Print :Name" /dev/stdin 2>/dev/null || true
}
PROFILE_NAME=$(profile_name "$PROFILE")
PROFILE_NAME_AUV3=$(profile_name "$PROFILE_AUV3")
echo "Profile name (app):  $PROFILE_NAME"
echo "Profile name (AUv3): $PROFILE_NAME_AUV3"

# ── Upload secrets ────────────────────────────────────────────────────────────
echo ""
echo "Uploading secrets to $REPO ..."

gh secret set IOS_CERTIFICATE_P12 \
    --repo "$REPO" \
    --body "$(base64 < "$CERT_P12")"

gh secret set IOS_CERTIFICATE_PASSWORD \
    --repo "$REPO" \
    --body "$CERT_PASSWORD"

gh secret set IOS_PROVISIONING_PROFILE \
    --repo "$REPO" \
    --body "$(base64 < "$PROFILE")"

gh secret set IOS_PROVISIONING_PROFILE_AUV3 \
    --repo "$REPO" \
    --body "$(base64 < "$PROFILE_AUV3")"

gh secret set IOS_PROFILE_SPECIFIER \
    --repo "$REPO" \
    --body "$PROFILE_NAME"

gh secret set IOS_PROFILE_SPECIFIER_AUV3 \
    --repo "$REPO" \
    --body "$PROFILE_NAME_AUV3"

echo ""
echo "Done. Secrets uploaded:"
echo "  IOS_CERTIFICATE_P12"
echo "  IOS_CERTIFICATE_PASSWORD"
echo "  IOS_PROVISIONING_PROFILE       ($PROFILE_NAME)"
echo "  IOS_PROVISIONING_PROFILE_AUV3  ($PROFILE_NAME_AUV3)"
echo "  IOS_PROFILE_SPECIFIER"
echo "  IOS_PROFILE_SPECIFIER_AUV3"
echo ""
echo "Free Apple ID profiles expire in 7 days. Re-run after opening Xcode"
echo "and building to a device to refresh them."
