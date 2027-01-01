#!/usr/bin/env bash
# Resolve staged room-library notices before creating a package.
lan_notices_dir=
if [[ -n ${LAN_TLS_NOTICES:-} ]]; then
    lan_notices_dir=$LAN_TLS_NOTICES
elif [[ -n ${LAN_TLS_PREFIX:-} ]]; then
    lan_notices_dir=${LAN_TLS_PREFIX%/}/../lan-notices
elif [[ -f build/lan-tls/prefix/lib/libmbedtls.a ]]; then
    lan_notices_dir=build/lan-tls/lan-notices
fi
if [[ -n $lan_notices_dir ]]; then
    for lan_notice in MBEDTLS-LICENSE.txt TF-PSA-CRYPTO-LICENSE.txt; do
        if [[ ! -s $lan_notices_dir/$lan_notice ]]; then
            printf 'Room library notice is missing or empty: %s\n' "$lan_notices_dir/$lan_notice" >&2
            return 1
        fi
    done
fi
