// SPDX-License-Identifier: GPL-2.0-or-later
#include "wire.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <mbedtls/aes.h>
#include <mbedtls/gcm.h>
#include <zlib.h>

enum { ENCRYPTED = 1, COMPRESSED = 2, GCM = 8, TAG = 16 };

static void put32(unsigned char *p, uint32_t n)
{
    for (int i = 3; i >= 0; i--, n >>= 8)
        p[i] = (unsigned char)n;
}

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | p[3];
}

static int nonce(unsigned char *p)
{
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    size_t done = 0;
    while (done < 16) {
        ssize_t length = read(fd, p + done, 16 - done);
        if (length < 0 && errno == EINTR)
            continue;
        if (length <= 0)
            break;
        done += (size_t)length;
    }
    close(fd);
    return done == 16 ? 0 : -1;
}

static int gcm_crypt(const unsigned char key[16], unsigned char *header,
                     unsigned char *input, unsigned char *output,
                     size_t length, unsigned char *tag, bool encode)
{
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (rc == 0 && encode)
        rc = mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, length,
                                     header + 16, 16, header, UC_HEADER,
                                     input, output, TAG, tag);
    else if (rc == 0)
        rc = mbedtls_gcm_auth_decrypt(&ctx, length, header + 16, 16,
                                     header, UC_HEADER, tag, TAG, input, output);
    mbedtls_gcm_free(&ctx);
    return rc;
}

static int cbc_crypt(const unsigned char key[16], const unsigned char *iv,
                     const unsigned char *input, unsigned char *output,
                     size_t length, bool encode)
{
    unsigned char mutable_iv[16];
    memcpy(mutable_iv, iv, sizeof(mutable_iv));
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    int rc = encode ? mbedtls_aes_setkey_enc(&ctx, key, 128)
                    : mbedtls_aes_setkey_dec(&ctx, key, 128);
    if (rc == 0)
        rc = mbedtls_aes_crypt_cbc(&ctx, encode ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT,
                                  length, mutable_iv, input, output);
    mbedtls_aes_free(&ctx);
    return rc;
}

int uc_encode(struct uc_wire *wire, const unsigned char mac[6],
              const unsigned char key[16], bool gcm, const char *json,
              size_t *size)
{
    size_t json_size = strlen(json);
    if (json_size > UC_LIMIT)
        return -1;
    z_stream stream = {
        .next_in = (unsigned char *)json, .avail_in = json_size,
        .next_out = wire->work, .avail_out = UC_LIMIT,
    };
    /* A short history and small hash table suffice for inform JSON. */
    if (deflateInit2(&stream, Z_BEST_SPEED, Z_DEFLATED, 12, 2,
                     Z_DEFAULT_STRATEGY) != Z_OK)
        return -1;
    int compressed = deflate(&stream, Z_FINISH);
    size_t length = stream.total_out;
    deflateEnd(&stream);
    if (compressed != Z_STREAM_END)
        return -1;

    unsigned char *header = wire->packet;
    unsigned char *payload = header + UC_HEADER;
    memset(header, 0, UC_HEADER);
    memcpy(header, "TNBU", 4);
    memcpy(header + 8, mac, 6);
    header[15] = ENCRYPTED | COMPRESSED | (gcm ? GCM : 0);
    if (nonce(header + 16))
        return -1;
    put32(header + 32, 1);
    if (gcm) {
        put32(header + 36, length + TAG);
        *size = UC_HEADER + length + TAG;
        return gcm_crypt(key, header, wire->work, payload, length,
                         payload + length, true);
    }

    size_t pad = 16 - length % 16;
    memset(wire->work + length, (int)pad, pad);
    length += pad;
    put32(header + 36, length);
    *size = UC_HEADER + length;
    return cbc_crypt(key, header + 16, wire->work, payload, length, true);
}

int uc_decode(struct uc_wire *wire, const unsigned char mac[6],
              const unsigned char key[16], bool require_gcm, size_t size)
{
    unsigned char *header = wire->packet;
    unsigned char *payload = header + UC_HEADER;
    if (size < UC_HEADER || size > sizeof(wire->packet) ||
        memcmp(header, "TNBU", 4) || get32(header + 32) != 1)
        return -1;
    static const unsigned char zero_mac[6];
    if (memcmp(header + 8, mac, 6) && memcmp(header + 8, zero_mac, 6))
        return -1;

    size_t length = size - UC_HEADER;
    unsigned flags = header[15];
    if (header[14] || (flags & ~(ENCRYPTED | COMPRESSED | GCM)) ||
        !(flags & ENCRYPTED) || length != get32(header + 36) ||
        (require_gcm && !(flags & GCM)))
        return -1;
    if (flags & GCM) {
        if (length <= TAG)
            return -1;
        length -= TAG;
        if (gcm_crypt(key, header, payload, wire->work, length,
                      payload + length, false))
            return -1;
    } else {
        if (length == 0 || length % 16 ||
            cbc_crypt(key, header + 16, payload, wire->work, length, false))
            return -1;
        unsigned pad = wire->work[length - 1];
        if (!pad || pad > 16)
            return -1;
        for (unsigned i = 1; i <= pad; i++)
            if (wire->work[length - i] != pad)
                return -1;
        length -= pad;
    }

    if (flags & COMPRESSED) {
        unsigned long output = UC_LIMIT;
        unsigned long consumed = length;
        if (uncompress2(wire->plain, &output, wire->work, &consumed) != Z_OK ||
            consumed != length)
            return -1;
        length = output;
    } else {
        if (length > UC_LIMIT)
            return -1;
        memcpy(wire->plain, wire->work, length);
    }
    if (length == 0 || memchr(wire->plain, 0, length))
        return -1;
    wire->plain[length] = 0;
    return 0;
}
