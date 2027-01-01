/* Temporary certificate for one private room. */
#ifndef OPENUG2_LAN_IDENTITY_H
#define OPENUG2_LAN_IDENTITY_H

#include <stdlib.h>
#include <string.h>

#include <mbedtls/asn1.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#define LAN_IDENTITY_HOSTNAME "openug2.local"

typedef struct {
    mbedtls_x509_crt cert;
    mbedtls_pk_context pk;
    mbedtls_svc_key_id_t key;
} LanIdentity;

/* The caller initializes PSA first and supplies a zero-initialized object.
 * The matching free operation must also run when creation fails. */
static int lan_identity_create(LanIdentity *id)
{
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    mbedtls_x509write_cert writer;
    unsigned char serial[16];
    unsigned char server_auth[] = MBEDTLS_OID_SERVER_AUTH;
    mbedtls_asn1_sequence usage = {
        { MBEDTLS_ASN1_OID, sizeof(server_auth) - 1, server_auth }, NULL
    };
    unsigned char *der = NULL;
    int len, ok = 0;
    const size_t der_size = 2048;

    if (!id) return 0;
    mbedtls_x509_crt_init(&id->cert);
    mbedtls_pk_init(&id->pk);
    id->key = MBEDTLS_SVC_KEY_ID_INIT;
    mbedtls_x509write_crt_init(&writer);

    psa_set_key_lifetime(&attrs, PSA_KEY_LIFETIME_VOLATILE);
    psa_set_key_type(&attrs, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attrs, 256);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_SIGN_HASH);
    /* Match the library's configured ECDSA variant for the TLS key. */
    psa_set_key_algorithm(&attrs, MBEDTLS_PK_ALG_ECDSA(PSA_ALG_SHA_256));
    if (psa_generate_key(&attrs, &id->key) != PSA_SUCCESS) goto done;
    if (mbedtls_pk_wrap_psa(&id->pk, id->key) != 0) goto done;
    if (psa_generate_random(serial, sizeof serial) != PSA_SUCCESS) goto done;
    /* A positive, nonzero 127-bit serial. */
    serial[0] = (unsigned char)((serial[0] & 0x7f) | 0x40);

    mbedtls_x509write_crt_set_version(&writer, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_subject_key(&writer, &id->pk);
    mbedtls_x509write_crt_set_issuer_key(&writer, &id->pk);
    mbedtls_x509write_crt_set_md_alg(&writer, MBEDTLS_MD_SHA256);
    if (mbedtls_x509write_crt_set_serial_raw(&writer, serial, sizeof serial) != 0 ||
        mbedtls_x509write_crt_set_subject_name(&writer, "CN=" LAN_IDENTITY_HOSTNAME) != 0 ||
        mbedtls_x509write_crt_set_issuer_name(&writer, "CN=" LAN_IDENTITY_HOSTNAME) != 0 ||
        mbedtls_x509write_crt_set_validity(&writer, "19700101000000", "99991231235959") != 0 ||
        mbedtls_x509write_crt_set_basic_constraints(&writer, 0, -1) != 0 ||
        mbedtls_x509write_crt_set_key_usage(&writer, MBEDTLS_X509_KU_DIGITAL_SIGNATURE) != 0 ||
        mbedtls_x509write_crt_set_ext_key_usage(&writer, &usage) != 0) goto done;
    der = malloc(der_size);
    if (!der) goto done;
    len = mbedtls_x509write_crt_der(&writer, der, der_size);
    if (len <= 0 || (size_t)len > der_size) goto done;
    if (mbedtls_x509_crt_parse_der(&id->cert, der + der_size - (size_t)len,
                                    (size_t)len) != 0) goto done;
    ok = 1;
done:
    free(der);
    mbedtls_x509write_crt_free(&writer);
    psa_reset_key_attributes(&attrs);
    return ok;
}

static void lan_identity_free(LanIdentity *id)
{
    if (!id) return;
    mbedtls_x509_crt_free(&id->cert);
    mbedtls_pk_free(&id->pk);
    if (!mbedtls_svc_key_id_is_null(id->key)) (void)psa_destroy_key(id->key);
    id->key = MBEDTLS_SVC_KEY_ID_INIT;
}

static int lan_identity_fingerprint(const mbedtls_x509_crt *crt,
                                    unsigned char out[32])
{
    size_t written = 0;
    if (!out) return 0;
    memset(out, 0, 32);
    if (!crt || !crt->raw.p || !crt->raw.len ||
        psa_hash_compute(PSA_ALG_SHA_256, crt->raw.p, crt->raw.len,
                         out, 32, &written) != PSA_SUCCESS || written != 32) {
        memset(out, 0, 32);
        return 0;
    }
    return 1;
}
#endif
