#!/usr/bin/env bash
# Authorized encrypted-only Mac runner bridge. Keys enter only through sealed
# secrets. No raw console output from decrypted title code, no plaintext
# artifacts, no Game assets, icon, IPA or signing.
set -euo pipefail
umask 077
[[ $# == 7 ]] || { echo 'Private link wrapper argument error'; exit 64; }
support=$(cd "$1" && pwd -P); upstream=$(cd "$2" && pwd -P)
cipher=$3; age=$4; mvk=$5; bundle=$6; output=$7
[[ -x "$age" && -f "$cipher" && ! -e "$output" && ! -L "$output" ]] || { echo 'Private link prerequisites unavailable'; exit 1; }
[[ "$bundle" =~ ^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$ ]] || { echo 'Invalid intended bundle identifier'; exit 1; }
[[ -n "$CS_LINK_INPUT_IDENTITY" && -n "$CS_LINK_OUTPUT_RECIPIENT" ]] || { echo 'Authorized encrypted link secrets unavailable'; exit 1; }
# Exact one-time private directory; trap deletes only the generated workspace.
work=$(mktemp -d "$RUNNER_TEMP/cs-private-code-link.XXXXXXXX")
chmod 700 "$work"
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT TERM
# Do not echo or propagate the identity as a command-line argument or app env.
printf '%s\n' "$CS_LINK_INPUT_IDENTITY" > "$work/input.identity"
printf '%s\n' "$CS_LINK_OUTPUT_RECIPIENT" > "$work/output.recipient"
unset CS_LINK_INPUT_IDENTITY CS_LINK_OUTPUT_RECIPIENT
chmod 600 "$work/input.identity" "$work/output.recipient"
diag="$work/diagnostics.txt"; : > "$diag"
sealed="$work/encrypted-result.tar.gz.age"
# Separate shell retains its own errexit/pipefail even under this conditional.
if bash "$support/packaging/private-binary-link-core.sh" "$support" "$upstream" "$cipher" "$work" "$age" "$mvk" "$bundle" >"$diag" 2>&1; then
    app=$(sed -n '1p' "$work/locations.private.txt"); linkmap=$(sed -n '2p' "$work/locations.private.txt")
    python3 -B "$support/packaging/pack-private-encrypted-link-result.py" --status linked-device-binary-only \
      --app "$app" --proof "$work/link-proof.json" --link-map "$linkmap" 2>>"$diag" | \
      "$age" -R "$work/output.recipient" -o "$sealed" 2>>"$diag"
    test -s "$sealed"; mv -- "$sealed" "$output"
    echo 'Private device binary-link proof encrypted; no title resources or installable IPA.'
else
    # After a genuine successful Xcode build, preserve the same strictly
    # allowlisted encrypted executable-only checkpoint if the post-link proof
    # fails. Independent local QA must still verify all link obligations. A
    # failed CMake/build has no marker and MUST NOT return a candidate binary.
    if [[ -f "$work/xcode-build-succeeded.private.json" && -f "$work/locations.private.txt" ]]; then
        app=$(sed -n '1p' "$work/locations.private.txt"); linkmap=$(sed -n '2p' "$work/locations.private.txt")
        pending=(--status proof-pending-device-binary-only --app "$app" --link-map "$linkmap"
            --archive "$work/input/title.a" --binding "$work/input/binding.json"
            --build-marker "$work/xcode-build-succeeded.private.json"
            --binary-marker "$work/config/project/CS_PRIVATE_BINARY_LINK_ONLY.txt" --bundle-id "$bundle" --minimum 15.0)
        if [[ "$CS_LINK_ALLOW_ENCRYPTED_DIAGNOSTICS" == true ]]; then pending+=(--diagnostics "$diag"); fi
        if python3 -B "$support/packaging/pack-private-encrypted-link-result.py" "${pending[@]}" 2>>"$diag" | \
            "$age" -R "$work/output.recipient" -o "$sealed" 2>>"$diag" && [[ -s "$sealed" && ! -L "$sealed" ]]; then
            mv -- "$sealed" "$output"
            echo 'Actual Xcode device binary linked; encrypted executable-only checkpoint returned with proof pending independent verification. Not a signed IPA.'
            exit 1
        fi
        rm -f -- "$sealed"
    fi
    args=(--status link-failed)
    if [[ "$CS_LINK_ALLOW_ENCRYPTED_DIAGNOSTICS" == true ]]; then args+=(--diagnostics "$diag"); fi
    python3 -B "$support/packaging/pack-private-encrypted-link-result.py" "${args[@]}" 2>>"$diag" | \
      "$age" -R "$work/output.recipient" -o "$sealed" 2>>"$diag"
    test -s "$sealed"; mv -- "$sealed" "$output"
    echo 'Private device binary link did not complete. Authorized encrypted status/result available to the owner.'
    exit 1
fi
