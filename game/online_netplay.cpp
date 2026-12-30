/* Made by game/make_source.py from client/: change that, not this. */

#include "online_netplay.h"

#include <string.h>

/* ---------- Monocypher, the parts used (its licence follows) */

extern "C" {
// Monocypher version 4.0.3
//
// This file is dual-licensed.  Choose whichever licence you want from
// the two licences listed below.
//
// The first licence is a regular 2-clause BSD licence.  The second licence
// is the CC-0 from Creative Commons. It is intended to release Monocypher
// to the public domain.  The BSD licence serves as a fallback option.
//
// SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0
//
// ------------------------------------------------------------------------
//
// Copyright (c) 2017-2019, Loup Vaillant
// All rights reserved.
//
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the
//    distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// ------------------------------------------------------------------------
//
// Written in 2017-2019 by Loup Vaillant
//
// To the extent possible under law, the author(s) have dedicated all copyright
// and related neighboring rights to this software to the public domain
// worldwide.  This software is distributed without any warranty.
//
// You should have received a copy of the CC0 Public Domain Dedication along
// with this software.  If not, see
// <https://creativecommons.org/publicdomain/zero/1.0/>

#ifndef MONOCYPHER_H
#define MONOCYPHER_H


// Constant time comparisons
// -------------------------

// Return 0 if a and b are equal, -1 otherwise
int online_crypto_verify16(const uint8_t a[16], const uint8_t b[16]);
int online_crypto_verify32(const uint8_t a[32], const uint8_t b[32]);


// Erase sensitive data
// --------------------
void online_crypto_wipe(void *secret, size_t size);


// Authenticated encryption
// ------------------------
void online_crypto_aead_lock(uint8_t       *cipher_text,
                      uint8_t        mac  [16],
                      const uint8_t  key  [32],
                      const uint8_t  nonce[24],
                      const uint8_t *ad,         size_t ad_size,
                      const uint8_t *plain_text, size_t text_size);
int online_crypto_aead_unlock(uint8_t       *plain_text,
                       const uint8_t  mac  [16],
                       const uint8_t  key  [32],
                       const uint8_t  nonce[24],
                       const uint8_t *ad,          size_t ad_size,
                       const uint8_t *cipher_text, size_t text_size);

// Authenticated stream
// --------------------
typedef struct {
	uint64_t counter;
	uint8_t  key[32];
	uint8_t  nonce[8];
} crypto_aead_ctx;

void online_crypto_aead_init_x(crypto_aead_ctx *ctx,
                        const uint8_t key[32], const uint8_t nonce[24]);

void online_crypto_aead_write(crypto_aead_ctx *ctx,
                       uint8_t         *cipher_text,
                       uint8_t          mac[16],
                       const uint8_t   *ad        , size_t ad_size,
                       const uint8_t   *plain_text, size_t text_size);
int online_crypto_aead_read(crypto_aead_ctx *ctx,
                     uint8_t         *plain_text,
                     const uint8_t    mac[16],
                     const uint8_t   *ad        , size_t ad_size,
                     const uint8_t   *cipher_text, size_t text_size);


// General purpose hash (BLAKE2b)
// ------------------------------

// Direct interface
void online_crypto_blake2b(uint8_t *hash,          size_t hash_size,
                    const uint8_t *message, size_t message_size);

void online_crypto_blake2b_keyed(uint8_t *hash,          size_t hash_size,
                          const uint8_t *key,     size_t key_size,
                          const uint8_t *message, size_t message_size);

// Incremental interface
typedef struct {
	// Do not rely on the size or contents of this type,
	// for they may change without notice.
	uint64_t hash[8];
	uint64_t input_offset[2];
	uint64_t input[16];
	size_t   input_idx;
	size_t   hash_size;
} crypto_blake2b_ctx;

void online_crypto_blake2b_init(crypto_blake2b_ctx *ctx, size_t hash_size);
void online_crypto_blake2b_keyed_init(crypto_blake2b_ctx *ctx, size_t hash_size,
                               const uint8_t *key, size_t key_size);
void online_crypto_blake2b_update(crypto_blake2b_ctx *ctx,
                           const uint8_t *message, size_t message_size);
void online_crypto_blake2b_final(crypto_blake2b_ctx *ctx, uint8_t *hash);


// Password key derivation (Argon2)
// --------------------------------
#define CRYPTO_ARGON2_D  0
#define CRYPTO_ARGON2_I  1
#define CRYPTO_ARGON2_ID 2

typedef struct {
	uint32_t algorithm;  // Argon2d, Argon2i, Argon2id
	uint32_t nb_blocks;  // memory hardness, >= 8 * nb_lanes
	uint32_t nb_passes;  // CPU hardness, >= 1 (>= 3 recommended for Argon2i)
	uint32_t nb_lanes;   // parallelism level (single threaded anyway)
} crypto_argon2_config;

typedef struct {
	const uint8_t *pass;
	const uint8_t *salt;
	uint32_t pass_size;
	uint32_t salt_size;  // 16 bytes recommended
} crypto_argon2_inputs;

typedef struct {
	const uint8_t *key; // may be NULL if no key
	const uint8_t *ad;  // may be NULL if no additional data
	uint32_t key_size;  // 0 if no key (32 bytes recommended otherwise)
	uint32_t ad_size;   // 0 if no additional data
} crypto_argon2_extras;

extern const crypto_argon2_extras online_crypto_argon2_no_extras;

void online_crypto_argon2(uint8_t *hash, uint32_t hash_size, void *work_area,
                   crypto_argon2_config config,
                   crypto_argon2_inputs inputs,
                   crypto_argon2_extras extras);


// Key exchange (X-25519)
// ----------------------

// Shared secrets are not quite random.
// Hash them to derive an actual shared key.
void online_crypto_x25519_public_key(uint8_t       public_key[32],
                              const uint8_t secret_key[32]);
void online_crypto_x25519(uint8_t       raw_shared_secret[32],
                   const uint8_t your_secret_key  [32],
                   const uint8_t their_public_key [32]);


// Signatures
// ----------


// EdDSA building blocks
void online_crypto_eddsa_trim_scalar(uint8_t out[32], const uint8_t in[32]);


// Chacha20
// --------

// Specialised hash.
// Used to hash X25519 shared secrets.
void online_crypto_chacha20_h(uint8_t       out[32],
                       const uint8_t key[32],
                       const uint8_t in [16]);

// Unauthenticated stream cipher.
// Don't forget to add authentication.
uint64_t online_crypto_chacha20_djb(uint8_t       *cipher_text,
                             const uint8_t *plain_text,
                             size_t         text_size,
                             const uint8_t  key[32],
                             const uint8_t  nonce[8],
                             uint64_t       ctr);


// Poly 1305
// ---------

// This is a *one time* authenticator.
// Disclosing the mac reveals the key.
// See crypto_lock() on how to use it properly.


// Incremental interface
typedef struct {
	// Do not rely on the size or contents of this type,
	// for they may change without notice.
	uint8_t  c[16];  // chunk of the message
	size_t   c_idx;  // How many bytes are there in the chunk.
	uint32_t r  [4]; // constant multiplier (from the secret key)
	uint32_t pad[4]; // random number added at the end (from the secret key)
	uint32_t h  [5]; // accumulated hash
} crypto_poly1305_ctx;

void online_crypto_poly1305_init  (crypto_poly1305_ctx *ctx, const uint8_t key[32]);
void online_crypto_poly1305_update(crypto_poly1305_ctx *ctx,
                            const uint8_t *message, size_t message_size);
void online_crypto_poly1305_final (crypto_poly1305_ctx *ctx, uint8_t mac[16]);


// Elligator 2
// -----------


#endif // MONOCYPHER_H

// Monocypher version 4.0.3
//
// This file is dual-licensed.  Choose whichever licence you want from
// the two licences listed below.
//
// The first licence is a regular 2-clause BSD licence.  The second licence
// is the CC-0 from Creative Commons. It is intended to release Monocypher
// to the public domain.  The BSD licence serves as a fallback option.
//
// SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0
//
// ------------------------------------------------------------------------
//
// Copyright (c) 2017-2020, Loup Vaillant
// All rights reserved.
//
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the
//    distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// ------------------------------------------------------------------------
//
// Written in 2017-2020 by Loup Vaillant
//
// To the extent possible under law, the author(s) have dedicated all copyright
// and related neighboring rights to this software to the public domain
// worldwide.  This software is distributed without any warranty.
//
// You should have received a copy of the CC0 Public Domain Dedication along
// with this software.  If not, see
// <https://creativecommons.org/publicdomain/zero/1.0/>


/////////////////
/// Utilities ///
/////////////////
#define FOR_T(type, i, online_start, end) for (type i = (online_start); i < (end); i++)
#define FOR(i, online_start, end)         FOR_T(size_t, i, online_start, end)
#define COPY(dst, src, size)       FOR(_i_, 0, size) (dst)[_i_] = (src)[_i_]
#define ZERO(buf, size)            FOR(_i_, 0, size) (buf)[_i_] = 0
#define WIPE_CTX(ctx)              online_crypto_wipe(ctx   , sizeof(*(ctx)))
#define WIPE_BUFFER(buffer)        online_crypto_wipe(buffer, sizeof(buffer))
#define MIN(a, b)                  ((a) <= (b) ? (a) : (b))
#define MAX(a, b)                  ((a) >= (b) ? (a) : (b))

typedef int8_t   i8;
typedef uint8_t  u8;
typedef int16_t  i16;
typedef uint32_t u32;
typedef int32_t  i32;
typedef int64_t  i64;
typedef uint64_t u64;

static const u8 online_zero[128] = {0};

// returns the smallest positive integer y such that
// (x + y) % pow_2  == 0
// Basically, y is the "gap" missing to align x.
// Only works when pow_2 is a power of 2.
// Note: we use ~x+1 instead of -x to avoid compiler warnings
size_t online_gap(size_t x, size_t pow_2)
{
	return (~x + 1) & (pow_2 - 1);
}

u32 online_load24_le(const u8 s[3])
{
	return
		((u32)s[0] <<  0) |
		((u32)s[1] <<  8) |
		((u32)s[2] << 16);
}

u32 online_load32_le(const u8 s[4])
{
	return
		((u32)s[0] <<  0) |
		((u32)s[1] <<  8) |
		((u32)s[2] << 16) |
		((u32)s[3] << 24);
}

u64 online_load64_le(const u8 s[8])
{
	return online_load32_le(s) | ((u64)online_load32_le(s+4) << 32);
}

void online_store32_le(u8 out[4], u32 in)
{
	out[0] = (u8)(in      );
	out[1] = (u8)(in >>  8);
	out[2] = (u8)(in >> 16);
	out[3] = (u8)(in >> 24);
}

void online_store64_le(u8 out[8], u64 in)
{
	online_store32_le(out    , (u32)(in      ));
	online_store32_le(out + 4, (u32)(in >> 32));
}

void online_load32_le_buf (u32 *dst, const u8 *src, size_t size) {
	FOR(i, 0, size) { dst[i] = online_load32_le(src + i*4); }
}
void online_load64_le_buf (u64 *dst, const u8 *src, size_t size) {
	FOR(i, 0, size) { dst[i] = online_load64_le(src + i*8); }
}
void online_store32_le_buf(u8 *dst, const u32 *src, size_t size) {
	FOR(i, 0, size) { online_store32_le(dst + i*4, src[i]); }
}
void online_store64_le_buf(u8 *dst, const u64 *src, size_t size) {
	FOR(i, 0, size) { online_store64_le(dst + i*8, src[i]); }
}

u64 online_rotr64(u64 x, u64 n) { return (x >> n) ^ (x << (64 - n)); }
u32 online_rotl32(u32 x, u32 n) { return (x << n) ^ (x >> (32 - n)); }

int online_neq0(u64 diff)
{
	// constant time comparison to zero
	// return diff != 0 ? -1 : 0
	u64 half = (diff >> 32) | ((u32)diff);  // half < 2^32
	u64 eq0  = 1 & ((half - 1) >> 32);      // half == 0 ? 1 : 0
	return (int)eq0 - 1;                    // half == 0 ? 0 : -1
}

u64 online_x16(const u8 a[16], const u8 b[16])
{
	return (online_load64_le(a + 0) ^ online_load64_le(b + 0))
		|  (online_load64_le(a + 8) ^ online_load64_le(b + 8));
}
u64 online_x32(const u8 a[32],const u8 b[32]){return online_x16(a,b)| online_x16(a+16, b+16);}
int online_crypto_verify16(const u8 a[16], const u8 b[16]){ return online_neq0(online_x16(a, b)); }
int online_crypto_verify32(const u8 a[32], const u8 b[32]){ return online_neq0(online_x32(a, b)); }

void online_crypto_wipe(void *secret, size_t size)
{
	volatile u8 *v_secret = (u8*)secret;
	ZERO(v_secret, size);
}

/////////////////
/// Chacha 20 ///
/////////////////
#define QUARTERROUND(a, b, c, online_d)	\
	a += b;  online_d = online_rotl32(online_d ^ a, 16); \
	c += online_d;  b = online_rotl32(b ^ c, 12); \
	a += b;  online_d = online_rotl32(online_d ^ a,  8); \
	c += online_d;  b = online_rotl32(b ^ c,  7)

void online_chacha20_rounds(u32 out[16], const u32 in[16])
{
	// The temporary variables make Chacha20 10% faster.
	u32 t0  = in[ 0];  u32 t1  = in[ 1];  u32 t2  = in[ 2];  u32 t3  = in[ 3];
	u32 t4  = in[ 4];  u32 t5  = in[ 5];  u32 t6  = in[ 6];  u32 t7  = in[ 7];
	u32 t8  = in[ 8];  u32 t9  = in[ 9];  u32 t10 = in[10];  u32 t11 = in[11];
	u32 t12 = in[12];  u32 t13 = in[13];  u32 t14 = in[14];  u32 t15 = in[15];

	FOR (i, 0, 10) { // 20 rounds, 2 rounds per loop.
		QUARTERROUND(t0, t4, t8 , t12); // column 0
		QUARTERROUND(t1, t5, t9 , t13); // column 1
		QUARTERROUND(t2, t6, t10, t14); // column 2
		QUARTERROUND(t3, t7, t11, t15); // column 3
		QUARTERROUND(t0, t5, t10, t15); // diagonal 0
		QUARTERROUND(t1, t6, t11, t12); // diagonal 1
		QUARTERROUND(t2, t7, t8 , t13); // diagonal 2
		QUARTERROUND(t3, t4, t9 , t14); // diagonal 3
	}
	out[ 0] = t0;   out[ 1] = t1;   out[ 2] = t2;   out[ 3] = t3;
	out[ 4] = t4;   out[ 5] = t5;   out[ 6] = t6;   out[ 7] = t7;
	out[ 8] = t8;   out[ 9] = t9;   out[10] = t10;  out[11] = t11;
	out[12] = t12;  out[13] = t13;  out[14] = t14;  out[15] = t15;
}

static const u8 *online_chacha20_constant = (const u8*)"expand 32-byte k"; // 16 bytes

void online_crypto_chacha20_h(u8 out[32], const u8 key[32], const u8 in [16])
{
	u32 block[16];
	online_load32_le_buf(block     , online_chacha20_constant, 4);
	online_load32_le_buf(block +  4, key              , 8);
	online_load32_le_buf(block + 12, in               , 4);

	online_chacha20_rounds(block, block);

	// prevent reversal of the rounds by revealing only half of the buffer.
	online_store32_le_buf(out   , block   , 4); // constant
	online_store32_le_buf(out+16, block+12, 4); // counter and nonce
	WIPE_BUFFER(block);
}

u64 online_crypto_chacha20_djb(u8 *cipher_text, const u8 *plain_text,
                        size_t text_size, const u8 key[32], const u8 nonce[8],
                        u64 ctr)
{
	u32 input[16];
	online_load32_le_buf(input     , online_chacha20_constant, 4);
	online_load32_le_buf(input +  4, key              , 8);
	online_load32_le_buf(input + 14, nonce            , 2);
	input[12] = (u32) ctr;
	input[13] = (u32)(ctr >> 32);

	// Whole blocks
	u32    pool[16];
	size_t nb_blocks = text_size >> 6;
	FOR (i, 0, nb_blocks) {
		online_chacha20_rounds(pool, input);
		if (plain_text != NULL) {
			FOR (j, 0, 16) {
				u32 p = pool[j] + input[j];
				online_store32_le(cipher_text, p ^ online_load32_le(plain_text));
				cipher_text += 4;
				plain_text  += 4;
			}
		} else {
			FOR (j, 0, 16) {
				u32 p = pool[j] + input[j];
				online_store32_le(cipher_text, p);
				cipher_text += 4;
			}
		}
		input[12]++;
		if (input[12] == 0) {
			input[13]++;
		}
	}
	text_size &= 63;

	// Last (incomplete) block
	if (text_size > 0) {
		if (plain_text == NULL) {
			plain_text = online_zero;
		}
		online_chacha20_rounds(pool, input);
		u8 tmp[64];
		FOR (i, 0, 16) {
			online_store32_le(tmp + i*4, pool[i] + input[i]);
		}
		FOR (i, 0, text_size) {
			cipher_text[i] = tmp[i] ^ plain_text[i];
		}
		WIPE_BUFFER(tmp);
	}
	ctr = input[12] + ((u64)input[13] << 32) + (text_size > 0);

	WIPE_BUFFER(pool);
	WIPE_BUFFER(input);
	return ctr;
}


/////////////////
/// Poly 1305 ///
/////////////////

// h = (h + c) * r
// preconditions:
//   ctx->h <= 4_ffffffff_ffffffff_ffffffff_ffffffff
//   ctx->r <=   0ffffffc_0ffffffc_0ffffffc_0fffffff
//   end    <= 1
// Postcondition:
//   ctx->h <= 4_ffffffff_ffffffff_ffffffff_ffffffff
void online_poly_blocks(crypto_poly1305_ctx *ctx, const u8 *in,
                        size_t nb_blocks, unsigned end)
{
	// Local all the things!
	const u32 r0 = ctx->r[0];
	const u32 r1 = ctx->r[1];
	const u32 r2 = ctx->r[2];
	const u32 r3 = ctx->r[3];
	const u32 rr0 = (r0 >> 2) * 5;  // lose 2 bits...
	const u32 rr1 = (r1 >> 2) + r1; // rr1 == (r1 >> 2) * 5
	const u32 rr2 = (r2 >> 2) + r2; // rr1 == (r2 >> 2) * 5
	const u32 rr3 = (r3 >> 2) + r3; // rr1 == (r3 >> 2) * 5
	const u32 rr4 = r0 & 3;         // ...recover 2 bits
	u32 h0 = ctx->h[0];
	u32 h1 = ctx->h[1];
	u32 h2 = ctx->h[2];
	u32 h3 = ctx->h[3];
	u32 h4 = ctx->h[4];

	FOR (i, 0, nb_blocks) {
		// h + c, without carry propagation
		const u64 s0 = (u64)h0 + online_load32_le(in);  in += 4;
		const u64 s1 = (u64)h1 + online_load32_le(in);  in += 4;
		const u64 s2 = (u64)h2 + online_load32_le(in);  in += 4;
		const u64 s3 = (u64)h3 + online_load32_le(in);  in += 4;
		const u32 s4 =      h4 + end;

		// (h + c) * r, without carry propagation
		const u64 x0 = s0*r0+ s1*rr3+ s2*rr2+ s3*rr1+ s4*rr0;
		const u64 x1 = s0*r1+ s1*r0 + s2*rr3+ s3*rr2+ s4*rr1;
		const u64 x2 = s0*r2+ s1*r1 + s2*r0 + s3*rr3+ s4*rr2;
		const u64 x3 = s0*r3+ s1*r2 + s2*r1 + s3*r0 + s4*rr3;
		const u32 x4 =                                s4*rr4;

		// partial reduction modulo 2^130 - 5
		const u32 u5 = (u32)(x3 >> 32) + x4; // u5 <= 7ffffff5
		const u64 u0 = (u32)(u5 >>  2) * 5 + (x0 & 0xffffffff);
		const u64 u1 = (u32)(u0 >> 32)     + (x1 & 0xffffffff) + (x0 >> 32);
		const u64 u2 = (u32)(u1 >> 32)     + (x2 & 0xffffffff) + (x1 >> 32);
		const u64 u3 = (u32)(u2 >> 32)     + (x3 & 0xffffffff) + (x2 >> 32);
		const u32 u4 = (u32)(u3 >> 32)     + (u5 & 3); // u4 <= 4

		// Update the hash
		h0 = u0 & 0xffffffff;
		h1 = u1 & 0xffffffff;
		h2 = u2 & 0xffffffff;
		h3 = u3 & 0xffffffff;
		h4 = u4;
	}
	ctx->h[0] = h0;
	ctx->h[1] = h1;
	ctx->h[2] = h2;
	ctx->h[3] = h3;
	ctx->h[4] = h4;
}

void online_crypto_poly1305_init(crypto_poly1305_ctx *ctx, const u8 key[32])
{
	ZERO(ctx->h, 5); // Initial hash is zero
	ctx->c_idx = 0;
	// load r and pad (r has some of its bits cleared)
	online_load32_le_buf(ctx->r  , key   , 4);
	online_load32_le_buf(ctx->pad, key+16, 4);
	FOR (i, 0, 1) { ctx->r[i] &= 0x0fffffff; }
	FOR (i, 1, 4) { ctx->r[i] &= 0x0ffffffc; }
}

void online_crypto_poly1305_update(crypto_poly1305_ctx *ctx,
                            const u8 *message, size_t message_size)
{
	// Avoid undefined NULL pointer increments with empty messages
	if (message_size == 0) {
		return;
	}

	// Align ourselves with block boundaries
	size_t aligned = MIN(online_gap(ctx->c_idx, 16), message_size);
	FOR (i, 0, aligned) {
		ctx->c[ctx->c_idx] = *message;
		ctx->c_idx++;
		message++;
		message_size--;
	}

	// If block is complete, process it
	if (ctx->c_idx == 16) {
		online_poly_blocks(ctx, ctx->c, 1, 1);
		ctx->c_idx = 0;
	}

	// Process the message block by block
	size_t nb_blocks = message_size >> 4;
	online_poly_blocks(ctx, message, nb_blocks, 1);
	message      += nb_blocks << 4;
	message_size &= 15;

	// remaining bytes (we never complete a block here)
	FOR (i, 0, message_size) {
		ctx->c[ctx->c_idx] = message[i];
		ctx->c_idx++;
	}
}

void online_crypto_poly1305_final(crypto_poly1305_ctx *ctx, u8 mac[16])
{
	// Process the last block (if any)
	// We move the final 1 according to remaining input length
	// (this will add less than 2^130 to the last input block)
	if (ctx->c_idx != 0) {
		ZERO(ctx->c + ctx->c_idx, 16 - ctx->c_idx);
		ctx->c[ctx->c_idx] = 1;
		online_poly_blocks(ctx, ctx->c, 1, 0);
	}

	// check if we should subtract 2^130-5 by performing the
	// corresponding carry propagation.
	u64 c = 5;
	FOR (i, 0, 4) {
		c  += ctx->h[i];
		c >>= 32;
	}
	c += ctx->h[4];
	c  = (c >> 2) * 5; // shift the carry back to the beginning
	// c now indicates how many times we should subtract 2^130-5 (0 or 1)
	FOR (i, 0, 4) {
		c += (u64)ctx->h[i] + ctx->pad[i];
		online_store32_le(mac + i*4, (u32)c);
		c = c >> 32;
	}
	WIPE_CTX(ctx);
}


////////////////
/// BLAKE2 b ///
////////////////
static const u64 online_iv[8] = {
	0x6a09e667f3bcc908, 0xbb67ae8584caa73b,
	0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
	0x510e527fade682d1, 0x9b05688c2b3e6c1f,
	0x1f83d9abfb41bd6b, 0x5be0cd19137e2179,
};

void online_blake2b_compress(crypto_blake2b_ctx *ctx, int is_last_block)
{
	static const u8 sigma[12][16] = {
		{  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
		{ 14, 10,  4,  8,  9, 15, 13,  6,  1, 12,  0,  2, 11,  7,  5,  3 },
		{ 11,  8, 12,  0,  5,  2, 15, 13, 10, 14,  3,  6,  7,  1,  9,  4 },
		{  7,  9,  3,  1, 13, 12, 11, 14,  2,  6,  5, 10,  4,  0, 15,  8 },
		{  9,  0,  5,  7,  2,  4, 10, 15, 14,  1, 11, 12,  6,  8,  3, 13 },
		{  2, 12,  6, 10,  0, 11,  8,  3,  4, 13,  7,  5, 15, 14,  1,  9 },
		{ 12,  5,  1, 15, 14, 13,  4, 10,  0,  7,  6,  3,  9,  2,  8, 11 },
		{ 13, 11,  7, 14, 12,  1,  3,  9,  5,  0, 15,  4,  8,  6,  2, 10 },
		{  6, 15, 14,  9, 11,  3,  0,  8, 12,  2, 13,  7,  1,  4, 10,  5 },
		{ 10,  2,  8,  4,  7,  6,  1,  5, 15, 11,  9, 14,  3, 12, 13,  0 },
		{  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
		{ 14, 10,  4,  8,  9, 15, 13,  6,  1, 12,  0,  2, 11,  7,  5,  3 },
	};

	// increment input offset
	u64   *x = ctx->input_offset;
	size_t y = ctx->input_idx;
	x[0] += y;
	if (x[0] < y) {
		x[1]++;
	}

	// init work vector
	u64 v0 = ctx->hash[0];  u64 v8  = online_iv[0];
	u64 v1 = ctx->hash[1];  u64 v9  = online_iv[1];
	u64 v2 = ctx->hash[2];  u64 v10 = online_iv[2];
	u64 v3 = ctx->hash[3];  u64 v11 = online_iv[3];
	u64 v4 = ctx->hash[4];  u64 v12 = online_iv[4] ^ ctx->input_offset[0];
	u64 v5 = ctx->hash[5];  u64 v13 = online_iv[5] ^ ctx->input_offset[1];
	u64 v6 = ctx->hash[6];  u64 v14 = online_iv[6] ^ (u64)~(is_last_block - 1);
	u64 v7 = ctx->hash[7];  u64 v15 = online_iv[7];

	// mangle work vector
	u64 *input = ctx->input;
#define BLAKE2_G(a, b, c, online_d, x, y)	\
	a += b + x;  online_d = online_rotr64(online_d ^ a, 32); \
	c += online_d;      b = online_rotr64(b ^ c, 24); \
	a += b + y;  online_d = online_rotr64(online_d ^ a, 16); \
	c += online_d;      b = online_rotr64(b ^ c, 63)
#define BLAKE2_ROUND(i)	\
	BLAKE2_G(v0, v4, v8 , v12, input[sigma[i][ 0]], input[sigma[i][ 1]]); \
	BLAKE2_G(v1, v5, v9 , v13, input[sigma[i][ 2]], input[sigma[i][ 3]]); \
	BLAKE2_G(v2, v6, v10, v14, input[sigma[i][ 4]], input[sigma[i][ 5]]); \
	BLAKE2_G(v3, v7, v11, v15, input[sigma[i][ 6]], input[sigma[i][ 7]]); \
	BLAKE2_G(v0, v5, v10, v15, input[sigma[i][ 8]], input[sigma[i][ 9]]); \
	BLAKE2_G(v1, v6, v11, v12, input[sigma[i][10]], input[sigma[i][11]]); \
	BLAKE2_G(v2, v7, v8 , v13, input[sigma[i][12]], input[sigma[i][13]]); \
	BLAKE2_G(v3, v4, v9 , v14, input[sigma[i][14]], input[sigma[i][15]])

#ifdef BLAKE2_NO_UNROLLING
	FOR (i, 0, 12) {
		BLAKE2_ROUND(i);
	}
#else
	BLAKE2_ROUND(0);  BLAKE2_ROUND(1);  BLAKE2_ROUND(2);  BLAKE2_ROUND(3);
	BLAKE2_ROUND(4);  BLAKE2_ROUND(5);  BLAKE2_ROUND(6);  BLAKE2_ROUND(7);
	BLAKE2_ROUND(8);  BLAKE2_ROUND(9);  BLAKE2_ROUND(10); BLAKE2_ROUND(11);
#endif

	// update hash
	ctx->hash[0] ^= v0 ^ v8;   ctx->hash[1] ^= v1 ^ v9;
	ctx->hash[2] ^= v2 ^ v10;  ctx->hash[3] ^= v3 ^ v11;
	ctx->hash[4] ^= v4 ^ v12;  ctx->hash[5] ^= v5 ^ v13;
	ctx->hash[6] ^= v6 ^ v14;  ctx->hash[7] ^= v7 ^ v15;
}

void online_crypto_blake2b_keyed_init(crypto_blake2b_ctx *ctx, size_t hash_size,
                               const u8 *key, size_t key_size)
{
	// initial hash
	COPY(ctx->hash, online_iv, 8);
	ctx->hash[0] ^= 0x01010000 ^ (key_size << 8) ^ hash_size;

	ctx->input_offset[0] = 0;  // beginning of the input, no offset
	ctx->input_offset[1] = 0;  // beginning of the input, no offset
	ctx->hash_size       = hash_size;
	ctx->input_idx       = 0;
	ZERO(ctx->input, 16);

	// if there is a key, the first block is that key (padded with zeroes)
	if (key_size > 0) {
		u8 key_block[128] = {0};
		COPY(key_block, key, key_size);
		// same as calling crypto_blake2b_update(ctx, key_block , 128)
		online_load64_le_buf(ctx->input, key_block, 16);
		ctx->input_idx = 128;
		WIPE_BUFFER(key_block);
	}
}

void online_crypto_blake2b_init(crypto_blake2b_ctx *ctx, size_t hash_size)
{
	online_crypto_blake2b_keyed_init(ctx, hash_size, 0, 0);
}

void online_crypto_blake2b_update(crypto_blake2b_ctx *ctx,
                           const u8 *message, size_t message_size)
{
	// Avoid undefined NULL pointer increments with empty messages
	if (message_size == 0) {
		return;
	}

	// Align with word boundaries
	if ((ctx->input_idx & 7) != 0) {
		size_t nb_bytes = MIN(online_gap(ctx->input_idx, 8), message_size);
		size_t word     = ctx->input_idx >> 3;
		size_t byte     = ctx->input_idx & 7;
		FOR (i, 0, nb_bytes) {
			ctx->input[word] |= (u64)message[i] << ((byte + i) << 3);
		}
		ctx->input_idx += nb_bytes;
		message        += nb_bytes;
		message_size   -= nb_bytes;
	}

	// Align with block boundaries (faster than byte by byte)
	if ((ctx->input_idx & 127) != 0) {
		size_t nb_words = MIN(online_gap(ctx->input_idx, 128), message_size) >> 3;
		online_load64_le_buf(ctx->input + (ctx->input_idx >> 3), message, nb_words);
		ctx->input_idx += nb_words << 3;
		message        += nb_words << 3;
		message_size   -= nb_words << 3;
	}

	// Process block by block
	size_t nb_blocks = message_size >> 7;
	FOR (i, 0, nb_blocks) {
		if (ctx->input_idx == 128) {
			online_blake2b_compress(ctx, 0);
		}
		online_load64_le_buf(ctx->input, message, 16);
		message += 128;
		ctx->input_idx = 128;
	}
	message_size &= 127;

	if (message_size != 0) {
		// Compress block & flush input buffer as needed
		if (ctx->input_idx == 128) {
			online_blake2b_compress(ctx, 0);
			ctx->input_idx = 0;
		}
		if (ctx->input_idx == 0) {
			ZERO(ctx->input, 16);
		}
		// Fill remaining words (faster than byte by byte)
		size_t nb_words = message_size >> 3;
		online_load64_le_buf(ctx->input, message, nb_words);
		ctx->input_idx += nb_words << 3;
		message        += nb_words << 3;
		message_size   -= nb_words << 3;

		// Fill remaining bytes
		FOR (i, 0, message_size) {
			size_t word = ctx->input_idx >> 3;
			size_t byte = ctx->input_idx & 7;
			ctx->input[word] |= (u64)message[i] << (byte << 3);
			ctx->input_idx++;
		}
	}
}

void online_crypto_blake2b_final(crypto_blake2b_ctx *ctx, u8 *hash)
{
	online_blake2b_compress(ctx, 1); // compress the last block
	size_t hash_size = MIN(ctx->hash_size, 64);
	size_t nb_words  = hash_size >> 3;
	online_store64_le_buf(hash, ctx->hash, nb_words);
	FOR (i, nb_words << 3, hash_size) {
		hash[i] = (ctx->hash[i >> 3] >> (8 * (i & 7))) & 0xff;
	}
	WIPE_CTX(ctx);
}

void online_crypto_blake2b_keyed(u8 *hash,          size_t hash_size,
                          const u8 *key,     size_t key_size,
                          const u8 *message, size_t message_size)
{
	crypto_blake2b_ctx ctx;
	online_crypto_blake2b_keyed_init(&ctx, hash_size, key, key_size);
	online_crypto_blake2b_update    (&ctx, message, message_size);
	online_crypto_blake2b_final     (&ctx, hash);
}

void online_crypto_blake2b(u8 *hash, size_t hash_size, const u8 *msg, size_t msg_size)
{
	online_crypto_blake2b_keyed(hash, hash_size, 0, 0, msg, msg_size);
}

//////////////
/// Argon2 ///
//////////////
// references to R, Z, Q etc. come from the spec

// Argon2 operates on 1024 byte blocks.
typedef struct { u64 a[128]; } blk;

// updates a BLAKE2 hash with a 32 bit word, little endian.
void online_blake_update_32(crypto_blake2b_ctx *ctx, u32 input)
{
	u8 buf[4];
	online_store32_le(buf, input);
	online_crypto_blake2b_update(ctx, buf, 4);
	WIPE_BUFFER(buf);
}

void online_blake_update_32_buf(crypto_blake2b_ctx *ctx,
                                const u8 *buf, u32 size)
{
	online_blake_update_32(ctx, size);
	online_crypto_blake2b_update(ctx, buf, size);
}


void online_copy_block(blk *o,const blk*in){FOR(i, 0, 128) o->a[i]  = in->a[i];}
void  online_xor_block(blk *o,const blk*in){FOR(i, 0, 128) o->a[i] ^= in->a[i];}

// Hash with a virtually unlimited digest size.
// Doesn't extract more entropy than the base hash function.
// Mainly used for filling a whole kilobyte block with pseudo-random bytes.
// (One could use a stream cipher with a seed hash as the key, but
//  this would introduce another dependency —and point of failure.)
void online_extended_hash(u8       *digest, u32 digest_size,
                          const u8 *input , u32 input_size)
{
	crypto_blake2b_ctx ctx;
	online_crypto_blake2b_init  (&ctx, MIN(digest_size, 64));
	online_blake_update_32      (&ctx, digest_size);
	online_crypto_blake2b_update(&ctx, input, input_size);
	online_crypto_blake2b_final (&ctx, digest);

	if (digest_size > 64) {
		// the conversion to u64 avoids integer overflow on
		// ludicrously big hash sizes.
		u32 r   = (u32)(((u64)digest_size + 31) >> 5) - 2;
		u32 i   =  1;
		u32 in  =  0;
		u32 out = 32;
		while (i < r) {
			// Input and output overlap. This is intentional
			online_crypto_blake2b(digest + out, 64, digest + in, 64);
			i   +=  1;
			in  += 32;
			out += 32;
		}
		online_crypto_blake2b(digest + out, digest_size - (32 * r), digest + in , 64);
	}
}

#define LSB(x) ((u64)(u32)x)
#define G(a, b, c, online_d)	\
	a += b + ((LSB(a) * LSB(b)) << 1);  online_d ^= a;  online_d = online_rotr64(online_d, 32); \
	c += online_d + ((LSB(c) * LSB(online_d)) << 1);  b ^= c;  b = online_rotr64(b, 24); \
	a += b + ((LSB(a) * LSB(b)) << 1);  online_d ^= a;  online_d = online_rotr64(online_d, 16); \
	c += online_d + ((LSB(c) * LSB(online_d)) << 1);  b ^= c;  b = online_rotr64(b, 63)
#define ROUND(v0,  v1,  v2,  v3,  v4,  v5,  v6,  v7,	\
              v8,  v9, v10, v11, v12, v13, v14, v15)	\
	G(v0, v4,  v8, v12);  G(v1, v5,  v9, v13); \
	G(v2, v6, v10, v14);  G(v3, v7, v11, v15); \
	G(v0, v5, v10, v15);  G(v1, v6, v11, v12); \
	G(v2, v7,  v8, v13);  G(v3, v4,  v9, v14)

// Core of the compression function G.  Computes Z from R in place.
void online_g_rounds(blk *b)
{
	// column rounds (work_block = Q)
	for (int i = 0; i < 128; i += 16) {
		ROUND(b->a[i   ], b->a[i+ 1], b->a[i+ 2], b->a[i+ 3],
		      b->a[i+ 4], b->a[i+ 5], b->a[i+ 6], b->a[i+ 7],
		      b->a[i+ 8], b->a[i+ 9], b->a[i+10], b->a[i+11],
		      b->a[i+12], b->a[i+13], b->a[i+14], b->a[i+15]);
	}
	// row rounds (b = Z)
	for (int i = 0; i < 16; i += 2) {
		ROUND(b->a[i   ], b->a[i+ 1], b->a[i+ 16], b->a[i+ 17],
		      b->a[i+32], b->a[i+33], b->a[i+ 48], b->a[i+ 49],
		      b->a[i+64], b->a[i+65], b->a[i+ 80], b->a[i+ 81],
		      b->a[i+96], b->a[i+97], b->a[i+112], b->a[i+113]);
	}
}

const crypto_argon2_extras online_crypto_argon2_no_extras = { 0, 0, 0, 0 };

void online_crypto_argon2(u8 *hash, u32 hash_size, void *work_area,
                   crypto_argon2_config config,
                   crypto_argon2_inputs inputs,
                   crypto_argon2_extras extras)
{
	const u32 segment_size = config.nb_blocks / config.nb_lanes / 4;
	const u32 lane_size    = segment_size * 4;
	const u32 nb_blocks    = lane_size * config.nb_lanes; // rounding down

	// work area seen as blocks (must be suitably aligned)
	blk *blocks = (blk*)work_area;
	{
		u8 initial_hash[72]; // 64 bytes plus 2 words for future hashes
		crypto_blake2b_ctx ctx;
		online_crypto_blake2b_init (&ctx, 64);
		online_blake_update_32     (&ctx, config.nb_lanes ); // p: number of "threads"
		online_blake_update_32     (&ctx, hash_size);
		online_blake_update_32     (&ctx, config.nb_blocks);
		online_blake_update_32     (&ctx, config.nb_passes);
		online_blake_update_32     (&ctx, 0x13);             // v: version number
		online_blake_update_32     (&ctx, config.algorithm); // y: Argon2i, Argon2d...
		online_blake_update_32_buf (&ctx, inputs.pass, inputs.pass_size);
		online_blake_update_32_buf (&ctx, inputs.salt, inputs.salt_size);
		online_blake_update_32_buf (&ctx, extras.key,  extras.key_size);
		online_blake_update_32_buf (&ctx, extras.ad,   extras.ad_size);
		online_crypto_blake2b_final(&ctx, initial_hash); // fill 64 first bytes only

		// fill first 2 blocks of each lane
		u8 hash_area[1024];
		FOR_T(u32, l, 0, config.nb_lanes) {
			FOR_T(u32, i, 0, 2) {
				online_store32_le(initial_hash + 64, i); // first  additional word
				online_store32_le(initial_hash + 68, l); // second additional word
				online_extended_hash(hash_area, 1024, initial_hash, 72);
				online_load64_le_buf(blocks[l * lane_size + i].a, hash_area, 128);
			}
		}

		WIPE_BUFFER(initial_hash);
		WIPE_BUFFER(hash_area);
	}

	// Argon2i and Argon2id start with constant time indexing
	int constant_time = config.algorithm != CRYPTO_ARGON2_D;

	// Fill (and re-fill) the rest of the blocks
	//
	// Note: even though each segment within the same slice can be
	// computed in parallel, (one thread per lane), we are computing
	// them sequentially, because Monocypher doesn't support threads.
	//
	// Yet optimal performance (and therefore security) requires one
	// thread per lane. The only reason Monocypher supports multiple
	// lanes is compatibility.
	blk tmp;
	FOR_T(u32, pass, 0, config.nb_passes) {
		FOR_T(u32, slice, 0, 4) {
			// On the first slice of the first pass,
			// blocks 0 and 1 are already filled, hence pass_offset.
			u32 pass_offset  = pass == 0 && slice == 0 ? 2 : 0;
			u32 slice_offset = slice * segment_size;

			// Argon2id switches back to non-constant time indexing
			// after the first two slices of the first pass
			if (slice == 2 && config.algorithm == CRYPTO_ARGON2_ID) {
				constant_time = 0;
			}

			// Each iteration of the following loop may be performed in
			// a separate thread.  All segments must be fully completed
			// before we start filling the next slice.
			FOR_T(u32, segment, 0, config.nb_lanes) {
				blk index_block;
				u32 index_ctr = 1;
				FOR_T (u32, block, pass_offset, segment_size) {
					// Current and previous blocks
					u32  lane_offset   = segment * lane_size;
					blk *segment_start = blocks + lane_offset + slice_offset;
					blk *current       = segment_start + block;
					blk *previous      =
						block == 0 && slice_offset == 0
						? segment_start + lane_size - 1
						: segment_start + block - 1;

					u64 index_seed;
					if (constant_time) {
						if (block == pass_offset || (block % 128) == 0) {
							// Fill or refresh deterministic indices block

							// seed the beginning of the block...
							ZERO(index_block.a, 128);
							index_block.a[0] = pass;
							index_block.a[1] = segment;
							index_block.a[2] = slice;
							index_block.a[3] = nb_blocks;
							index_block.a[4] = config.nb_passes;
							index_block.a[5] = config.algorithm;
							index_block.a[6] = index_ctr;
							index_ctr++;

							// ... then shuffle it
							online_copy_block(&tmp, &index_block);
							online_g_rounds  (&index_block);
							online_xor_block (&index_block, &tmp);
							online_copy_block(&tmp, &index_block);
							online_g_rounds  (&index_block);
							online_xor_block (&index_block, &tmp);
						}
						index_seed = index_block.a[block % 128];
					} else {
						index_seed = previous->a[0];
					}

					// Establish the reference set.  *Approximately* comprises:
					// - The last 3 slices (if they exist yet)
					// - The already constructed blocks in the current segment
					u32 next_slice   = ((slice + 1) % 4) * segment_size;
					u32 window_start = pass == 0 ? 0     : next_slice;
					u32 nb_segments  = pass == 0 ? slice : 3;
					u32 lane         =
						pass == 0 && slice == 0
						? segment
						: (u32)(index_seed >> 32) % config.nb_lanes;
					u32 window_size  =
						nb_segments * segment_size +
						(lane  == segment ? block-1 :
						 block == 0       ? (u32)-1 : 0);

					// Find reference block
					u64  j1        = index_seed & 0xffffffff; // block selector
					u64  x         = (j1 * j1)         >> 32;
					u64  y         = (window_size * x) >> 32;
					u64  z         = (window_size - 1) - y;
					u32  ref       = (u32)((window_start + z) % lane_size);
					u32  index     = lane * lane_size + ref;
					blk *reference = blocks + index;

					// Shuffle the previous & reference block
					// into the current block
					online_copy_block(&tmp, previous);
					online_xor_block (&tmp, reference);
					if (pass == 0) { online_copy_block(current, &tmp); }
					else           { online_xor_block (current, &tmp); }
					online_g_rounds  (&tmp);
					online_xor_block (current, &tmp);
				}
			}
		}
	}

	// Wipe temporary block
	volatile u64* p = tmp.a;
	ZERO(p, 128);

	// XOR last blocks of each lane
	blk *last_block = blocks + lane_size - 1;
	FOR_T (u32, lane, 1, config.nb_lanes) {
		blk *next_block = last_block + lane_size;
		online_xor_block(next_block, last_block);
		last_block = next_block;
	}

	// Serialize last block
	u8 final_block[1024];
	online_store64_le_buf(final_block, last_block->a, 128);

	// Wipe work area
	p = (u64*)work_area;
	ZERO(p, 128 * nb_blocks);

	// Hash the very last block with H' into the output hash
	online_extended_hash(hash, hash_size, final_block, 1024);
	WIPE_BUFFER(final_block);
}

////////////////////////////////////
/// Arithmetic modulo 2^255 - 19 ///
////////////////////////////////////
//  Originally taken from SUPERCOP's ref10 implementation.
//  A bit bigger than TweetNaCl, over 4 times faster.

// field element
typedef i32 fe[10];

static const fe online_sqrtm1  = {
	-32595792, -7943725, 9377950, 3500415, 12389472,
	-272473, -25146209, -2005654, 326686, 11406482,
};
static const fe online_d       = {
	-10913610, 13857413, -15372611, 6949391, 114729,
	-8787816, -6275908, -3247719, -18696448, -12055116,
};

void online_fe_0(fe h) {           ZERO(h  , 10); }
void online_fe_1(fe h) { h[0] = 1; ZERO(h+1,  9); }

void online_fe_copy(fe h,const fe f           ){FOR(i,0,10) h[i] =  f[i];      }
void online_fe_neg (fe h,const fe f           ){FOR(i,0,10) h[i] = -f[i];      }
void online_fe_add (fe h,const fe f,const fe g){FOR(i,0,10) h[i] = f[i] + g[i];}
void online_fe_sub (fe h,const fe f,const fe g){FOR(i,0,10) h[i] = f[i] - g[i];}

// Some compilers, when inlining fe_cswap() or fe_ccopy(), may introduce
// a timing leak.  It happens when it notices `b` has only 2 possible
// values, and either replace the arithmetic by a secret dependent
// branch, or (as has been observed), swap pointers instead of values,
// which intruduces a secret dependent index.
//
// We apply two mitigations here:
// - Add `volatile` in the mask declaration.
// - Unroll the copy loop (costs couple hundred bytes of binary code).
//
// As of June 2026, those mitigation work when applied separately or
// together.  Applying them both is currently overkill, but may help
// delay the day compilers grow clever enough to defeat it.  (The true
// fix is in the semantics of the language itself: C currently has no
// way to specify constant time code).
//
// Note (Loup): as of June 2026, the problem has yet to surface in
// fe_cswap(), but since this is almost the same code as fe_ccopy() I
// believe it is more prudent to apply the precaution there too.
void online_fe_cswap(fe f, fe g, int b)
{
	volatile i32 mask = -b; // -1 = 0xffffffff
	i32 x0 = (f[0] ^ g[0]) & mask;    f[0] = f[0] ^ x0;    g[0] = g[0] ^ x0;
	i32 x1 = (f[1] ^ g[1]) & mask;    f[1] = f[1] ^ x1;    g[1] = g[1] ^ x1;
	i32 x2 = (f[2] ^ g[2]) & mask;    f[2] = f[2] ^ x2;    g[2] = g[2] ^ x2;
	i32 x3 = (f[3] ^ g[3]) & mask;    f[3] = f[3] ^ x3;    g[3] = g[3] ^ x3;
	i32 x4 = (f[4] ^ g[4]) & mask;    f[4] = f[4] ^ x4;    g[4] = g[4] ^ x4;
	i32 x5 = (f[5] ^ g[5]) & mask;    f[5] = f[5] ^ x5;    g[5] = g[5] ^ x5;
	i32 x6 = (f[6] ^ g[6]) & mask;    f[6] = f[6] ^ x6;    g[6] = g[6] ^ x6;
	i32 x7 = (f[7] ^ g[7]) & mask;    f[7] = f[7] ^ x7;    g[7] = g[7] ^ x7;
	i32 x8 = (f[8] ^ g[8]) & mask;    f[8] = f[8] ^ x8;    g[8] = g[8] ^ x8;
	i32 x9 = (f[9] ^ g[9]) & mask;    f[9] = f[9] ^ x9;    g[9] = g[9] ^ x9;
}

void online_fe_ccopy(fe f, const fe g, int b)
{
	volatile i32 mask = -b; // -1 = 0xffffffff
	i32 x0 = (f[0] ^ g[0]) & mask;    f[0] = f[0] ^ x0;
	i32 x1 = (f[1] ^ g[1]) & mask;    f[1] = f[1] ^ x1;
	i32 x2 = (f[2] ^ g[2]) & mask;    f[2] = f[2] ^ x2;
	i32 x3 = (f[3] ^ g[3]) & mask;    f[3] = f[3] ^ x3;
	i32 x4 = (f[4] ^ g[4]) & mask;    f[4] = f[4] ^ x4;
	i32 x5 = (f[5] ^ g[5]) & mask;    f[5] = f[5] ^ x5;
	i32 x6 = (f[6] ^ g[6]) & mask;    f[6] = f[6] ^ x6;
	i32 x7 = (f[7] ^ g[7]) & mask;    f[7] = f[7] ^ x7;
	i32 x8 = (f[8] ^ g[8]) & mask;    f[8] = f[8] ^ x8;
	i32 x9 = (f[9] ^ g[9]) & mask;    f[9] = f[9] ^ x9;
}


// Signed carry propagation
// ------------------------
//
// Let t be a number.  It can be uniquely decomposed thus:
//
//    t = h*2^26 + l
//    such that -2^25 <= l < 2^25
//
// Let c = (t + 2^25) / 2^26            (rounded down)
//     c = (h*2^26 + l + 2^25) / 2^26   (rounded down)
//     c =  h   +   (l + 2^25) / 2^26   (rounded down)
//     c =  h                           (exactly)
// Because 0 <= l + 2^25 < 2^26
//
// Let u = t          - c*2^26
//     u = h*2^26 + l - h*2^26
//     u = l
// Therefore, -2^25 <= u < 2^25
//
// Additionally, if |t| < x, then |h| < x/2^26 (rounded down)
//
// Notations:
// - In C, 1<<25 means 2^25.
// - In C, x>>25 means floor(x / (2^25)).
// - All of the above applies with 25 & 24 as well as 26 & 25.
//
//
// Note on negative right shifts
// -----------------------------
//
// In C, x >> n, where x is a negative integer, is implementation
// defined.  In practice, all platforms do arithmetic shift, which is
// equivalent to division by 2^26, rounded down.  Some compilers, like
// GCC, even guarantee it.
//
// If we ever stumble upon a platform that does not propagate the sign
// bit (we won't), visible failures will show at the slightest test, and
// the signed shifts can be replaced by the following:
//
//     typedef struct { i64 x:39; } s25;
//     typedef struct { i64 x:38; } s26;
//     i64 shift25(i64 x) { s25 s; s.x = ((u64)x)>>25; return s.x; }
//     i64 shift26(i64 x) { s26 s; s.x = ((u64)x)>>26; return s.x; }
//
// Current compilers cannot optimise this, causing a 30% drop in
// performance.  Fairly expensive for something that never happens.
//
//
// Precondition
// ------------
//
// |t0|       < 2^63
// |t1|..|t9| < 2^62
//
// Algorithm
// ---------
// c   = t0 + 2^25 / 2^26   -- |c|  <= 2^36
// t0 -= c * 2^26           -- |t0| <= 2^25
// t1 += c                  -- |t1| <= 2^63
//
// c   = t4 + 2^25 / 2^26   -- |c|  <= 2^36
// t4 -= c * 2^26           -- |t4| <= 2^25
// t5 += c                  -- |t5| <= 2^63
//
// c   = t1 + 2^24 / 2^25   -- |c|  <= 2^38
// t1 -= c * 2^25           -- |t1| <= 2^24
// t2 += c                  -- |t2| <= 2^63
//
// c   = t5 + 2^24 / 2^25   -- |c|  <= 2^38
// t5 -= c * 2^25           -- |t5| <= 2^24
// t6 += c                  -- |t6| <= 2^63
//
// c   = t2 + 2^25 / 2^26   -- |c|  <= 2^37
// t2 -= c * 2^26           -- |t2| <= 2^25        < 1.1 * 2^25  (final t2)
// t3 += c                  -- |t3| <= 2^63
//
// c   = t6 + 2^25 / 2^26   -- |c|  <= 2^37
// t6 -= c * 2^26           -- |t6| <= 2^25        < 1.1 * 2^25  (final t6)
// t7 += c                  -- |t7| <= 2^63
//
// c   = t3 + 2^24 / 2^25   -- |c|  <= 2^38
// t3 -= c * 2^25           -- |t3| <= 2^24        < 1.1 * 2^24  (final t3)
// t4 += c                  -- |t4| <= 2^25 + 2^38 < 2^39
//
// c   = t7 + 2^24 / 2^25   -- |c|  <= 2^38
// t7 -= c * 2^25           -- |t7| <= 2^24        < 1.1 * 2^24  (final t7)
// t8 += c                  -- |t8| <= 2^63
//
// c   = t4 + 2^25 / 2^26   -- |c|  <= 2^13
// t4 -= c * 2^26           -- |t4| <= 2^25        < 1.1 * 2^25  (final t4)
// t5 += c                  -- |t5| <= 2^24 + 2^13 < 1.1 * 2^24  (final t5)
//
// c   = t8 + 2^25 / 2^26   -- |c|  <= 2^37
// t8 -= c * 2^26           -- |t8| <= 2^25        < 1.1 * 2^25  (final t8)
// t9 += c                  -- |t9| <= 2^63
//
// c   = t9 + 2^24 / 2^25   -- |c|  <= 2^38
// t9 -= c * 2^25           -- |t9| <= 2^24        < 1.1 * 2^24  (final t9)
// t0 += c * 19             -- |t0| <= 2^25 + 2^38*19 < 2^44
//
// c   = t0 + 2^25 / 2^26   -- |c|  <= 2^18
// t0 -= c * 2^26           -- |t0| <= 2^25        < 1.1 * 2^25  (final t0)
// t1 += c                  -- |t1| <= 2^24 + 2^18 < 1.1 * 2^24  (final t1)
//
// Postcondition
// -------------
//   |t0|, |t2|, |t4|, |t6|, |t8|  <  1.1 * 2^25
//   |t1|, |t3|, |t5|, |t7|, |t9|  <  1.1 * 2^24
#define FE_CARRY	\
	i64 c; \
	c = (t0 + ((i64)1<<25)) >> 26;  t0 -= c * ((i64)1 << 26);  t1 += c; \
	c = (t4 + ((i64)1<<25)) >> 26;  t4 -= c * ((i64)1 << 26);  t5 += c; \
	c = (t1 + ((i64)1<<24)) >> 25;  t1 -= c * ((i64)1 << 25);  t2 += c; \
	c = (t5 + ((i64)1<<24)) >> 25;  t5 -= c * ((i64)1 << 25);  t6 += c; \
	c = (t2 + ((i64)1<<25)) >> 26;  t2 -= c * ((i64)1 << 26);  t3 += c; \
	c = (t6 + ((i64)1<<25)) >> 26;  t6 -= c * ((i64)1 << 26);  t7 += c; \
	c = (t3 + ((i64)1<<24)) >> 25;  t3 -= c * ((i64)1 << 25);  t4 += c; \
	c = (t7 + ((i64)1<<24)) >> 25;  t7 -= c * ((i64)1 << 25);  t8 += c; \
	c = (t4 + ((i64)1<<25)) >> 26;  t4 -= c * ((i64)1 << 26);  t5 += c; \
	c = (t8 + ((i64)1<<25)) >> 26;  t8 -= c * ((i64)1 << 26);  t9 += c; \
	c = (t9 + ((i64)1<<24)) >> 25;  t9 -= c * ((i64)1 << 25);  t0 += c * 19; \
	c = (t0 + ((i64)1<<25)) >> 26;  t0 -= c * ((i64)1 << 26);  t1 += c; \
	h[0]=(i32)t0;  h[1]=(i32)t1;  h[2]=(i32)t2;  h[3]=(i32)t3;  h[4]=(i32)t4; \
	h[5]=(i32)t5;  h[6]=(i32)t6;  h[7]=(i32)t7;  h[8]=(i32)t8;  h[9]=(i32)t9

// Decodes a field element from a byte buffer.
// mask specifies how many bits we ignore.
// Traditionally we ignore 1. It's useful for EdDSA,
// which uses that bit to denote the sign of x.
// Elligator however uses positive representatives,
// which means ignoring 2 bits instead.
void online_fe_frombytes_mask(fe h, const u8 s[32], unsigned nb_mask)
{
	u32 mask = 0xffffff >> nb_mask;
	i64 t0 =  online_load32_le(s);                    // t0 < 2^32
	i64 t1 =  online_load24_le(s +  4) << 6;          // t1 < 2^30
	i64 t2 =  online_load24_le(s +  7) << 5;          // t2 < 2^29
	i64 t3 =  online_load24_le(s + 10) << 3;          // t3 < 2^27
	i64 t4 =  online_load24_le(s + 13) << 2;          // t4 < 2^26
	i64 t5 =  online_load32_le(s + 16);               // t5 < 2^32
	i64 t6 =  online_load24_le(s + 20) << 7;          // t6 < 2^31
	i64 t7 =  online_load24_le(s + 23) << 5;          // t7 < 2^29
	i64 t8 =  online_load24_le(s + 26) << 4;          // t8 < 2^28
	i64 t9 = (online_load24_le(s + 29) & mask) << 2;  // t9 < 2^25
	FE_CARRY;                                  // Carry precondition OK
}

void online_fe_frombytes(fe h, const u8 s[32])
{
	online_fe_frombytes_mask(h, s, 1);
}


// Precondition
//   |h[0]|, |h[2]|, |h[4]|, |h[6]|, |h[8]|  <  1.1 * 2^25
//   |h[1]|, |h[3]|, |h[5]|, |h[7]|, |h[9]|  <  1.1 * 2^24
//
// Therefore, |h| < 2^255-19
// There are two possibilities:
//
// - If h is positive, all we need to do is reduce its individual
//   limbs down to their tight positive range.
// - If h is negative, we also need to add 2^255-19 to it.
//   Or just remove 19 and chop off any excess bit.
void online_fe_tobytes(u8 s[32], const fe h)
{
	i32 t[10];
	COPY(t, h, 10);
	i32 q = (19 * t[9] + (((i32) 1) << 24)) >> 25;
	//                 |t9|                    < 1.1 * 2^24
	//  -1.1 * 2^24  <  t9                     < 1.1 * 2^24
	//  -21  * 2^24  <  19 * t9                < 21  * 2^24
	//  -2^29        <  19 * t9 + 2^24         < 2^29
	//  -2^29 / 2^25 < (19 * t9 + 2^24) / 2^25 < 2^29 / 2^25
	//  -16          < (19 * t9 + 2^24) / 2^25 < 16
	FOR (i, 0, 5) {
		q += t[2*i  ]; q >>= 26; // q = 0 or -1
		q += t[2*i+1]; q >>= 25; // q = 0 or -1
	}
	// q =  0 iff h >= 0
	// q = -1 iff h <  0
	// Adding q * 19 to h reduces h to its proper range.
	q *= 19;  // Shift carry back to the beginning
	FOR (i, 0, 5) {
		t[i*2  ] += q;  q = t[i*2  ] >> 26;  t[i*2  ] -= q * ((i32)1 << 26);
		t[i*2+1] += q;  q = t[i*2+1] >> 25;  t[i*2+1] -= q * ((i32)1 << 25);
	}
	// h is now fully reduced, and q represents the excess bit.

	online_store32_le(s +  0, ((u32)t[0] >>  0) | ((u32)t[1] << 26));
	online_store32_le(s +  4, ((u32)t[1] >>  6) | ((u32)t[2] << 19));
	online_store32_le(s +  8, ((u32)t[2] >> 13) | ((u32)t[3] << 13));
	online_store32_le(s + 12, ((u32)t[3] >> 19) | ((u32)t[4] <<  6));
	online_store32_le(s + 16, ((u32)t[5] >>  0) | ((u32)t[6] << 25));
	online_store32_le(s + 20, ((u32)t[6] >>  7) | ((u32)t[7] << 19));
	online_store32_le(s + 24, ((u32)t[7] >> 13) | ((u32)t[8] << 12));
	online_store32_le(s + 28, ((u32)t[8] >> 20) | ((u32)t[9] <<  6));

	WIPE_BUFFER(t);
}

// Precondition
// -------------
//   |f0|, |f2|, |f4|, |f6|, |f8|  <  1.65 * 2^26
//   |f1|, |f3|, |f5|, |f7|, |f9|  <  1.65 * 2^25
//
//   |g0|, |g2|, |g4|, |g6|, |g8|  <  1.65 * 2^26
//   |g1|, |g3|, |g5|, |g7|, |g9|  <  1.65 * 2^25
void online_fe_mul_small(fe h, const fe f, i32 g)
{
	i64 t0 = f[0] * (i64) g;  i64 t1 = f[1] * (i64) g;
	i64 t2 = f[2] * (i64) g;  i64 t3 = f[3] * (i64) g;
	i64 t4 = f[4] * (i64) g;  i64 t5 = f[5] * (i64) g;
	i64 t6 = f[6] * (i64) g;  i64 t7 = f[7] * (i64) g;
	i64 t8 = f[8] * (i64) g;  i64 t9 = f[9] * (i64) g;
	// |t0|, |t2|, |t4|, |t6|, |t8|  <  1.65 * 2^26 * 2^31  < 2^58
	// |t1|, |t3|, |t5|, |t7|, |t9|  <  1.65 * 2^25 * 2^31  < 2^57

	FE_CARRY; // Carry precondition OK
}

// Precondition
// -------------
//   |f0|, |f2|, |f4|, |f6|, |f8|  <  1.65 * 2^26
//   |f1|, |f3|, |f5|, |f7|, |f9|  <  1.65 * 2^25
//
//   |g0|, |g2|, |g4|, |g6|, |g8|  <  1.65 * 2^26
//   |g1|, |g3|, |g5|, |g7|, |g9|  <  1.65 * 2^25
void online_fe_mul(fe h, const fe f, const fe g)
{
	// Everything is unrolled and put in temporary variables.
	// We could roll the loop, but that would make curve25519 twice as slow.
	i32 f0 = f[0]; i32 f1 = f[1]; i32 f2 = f[2]; i32 f3 = f[3]; i32 f4 = f[4];
	i32 f5 = f[5]; i32 f6 = f[6]; i32 f7 = f[7]; i32 f8 = f[8]; i32 f9 = f[9];
	i32 g0 = g[0]; i32 g1 = g[1]; i32 g2 = g[2]; i32 g3 = g[3]; i32 g4 = g[4];
	i32 g5 = g[5]; i32 g6 = g[6]; i32 g7 = g[7]; i32 g8 = g[8]; i32 g9 = g[9];
	i32 F1 = f1*2; i32 F3 = f3*2; i32 F5 = f5*2; i32 F7 = f7*2; i32 F9 = f9*2;
	i32 G1 = g1*19;  i32 G2 = g2*19;  i32 G3 = g3*19;
	i32 G4 = g4*19;  i32 G5 = g5*19;  i32 G6 = g6*19;
	i32 G7 = g7*19;  i32 G8 = g8*19;  i32 G9 = g9*19;
	// |F1|, |F3|, |F5|, |F7|, |F9|  <  1.65 * 2^26
	// |G0|, |G2|, |G4|, |G6|, |G8|  <  2^31
	// |G1|, |G3|, |G5|, |G7|, |G9|  <  2^30

	i64 t0 = f0*(i64)g0 + F1*(i64)G9 + f2*(i64)G8 + F3*(i64)G7 + f4*(i64)G6
	       + F5*(i64)G5 + f6*(i64)G4 + F7*(i64)G3 + f8*(i64)G2 + F9*(i64)G1;
	i64 t1 = f0*(i64)g1 + f1*(i64)g0 + f2*(i64)G9 + f3*(i64)G8 + f4*(i64)G7
	       + f5*(i64)G6 + f6*(i64)G5 + f7*(i64)G4 + f8*(i64)G3 + f9*(i64)G2;
	i64 t2 = f0*(i64)g2 + F1*(i64)g1 + f2*(i64)g0 + F3*(i64)G9 + f4*(i64)G8
	       + F5*(i64)G7 + f6*(i64)G6 + F7*(i64)G5 + f8*(i64)G4 + F9*(i64)G3;
	i64 t3 = f0*(i64)g3 + f1*(i64)g2 + f2*(i64)g1 + f3*(i64)g0 + f4*(i64)G9
	       + f5*(i64)G8 + f6*(i64)G7 + f7*(i64)G6 + f8*(i64)G5 + f9*(i64)G4;
	i64 t4 = f0*(i64)g4 + F1*(i64)g3 + f2*(i64)g2 + F3*(i64)g1 + f4*(i64)g0
	       + F5*(i64)G9 + f6*(i64)G8 + F7*(i64)G7 + f8*(i64)G6 + F9*(i64)G5;
	i64 t5 = f0*(i64)g5 + f1*(i64)g4 + f2*(i64)g3 + f3*(i64)g2 + f4*(i64)g1
	       + f5*(i64)g0 + f6*(i64)G9 + f7*(i64)G8 + f8*(i64)G7 + f9*(i64)G6;
	i64 t6 = f0*(i64)g6 + F1*(i64)g5 + f2*(i64)g4 + F3*(i64)g3 + f4*(i64)g2
	       + F5*(i64)g1 + f6*(i64)g0 + F7*(i64)G9 + f8*(i64)G8 + F9*(i64)G7;
	i64 t7 = f0*(i64)g7 + f1*(i64)g6 + f2*(i64)g5 + f3*(i64)g4 + f4*(i64)g3
	       + f5*(i64)g2 + f6*(i64)g1 + f7*(i64)g0 + f8*(i64)G9 + f9*(i64)G8;
	i64 t8 = f0*(i64)g8 + F1*(i64)g7 + f2*(i64)g6 + F3*(i64)g5 + f4*(i64)g4
	       + F5*(i64)g3 + f6*(i64)g2 + F7*(i64)g1 + f8*(i64)g0 + F9*(i64)G9;
	i64 t9 = f0*(i64)g9 + f1*(i64)g8 + f2*(i64)g7 + f3*(i64)g6 + f4*(i64)g5
	       + f5*(i64)g4 + f6*(i64)g3 + f7*(i64)g2 + f8*(i64)g1 + f9*(i64)g0;
	// t0 < 0.67 * 2^61
	// t1 < 0.41 * 2^61
	// t2 < 0.52 * 2^61
	// t3 < 0.32 * 2^61
	// t4 < 0.38 * 2^61
	// t5 < 0.22 * 2^61
	// t6 < 0.23 * 2^61
	// t7 < 0.13 * 2^61
	// t8 < 0.09 * 2^61
	// t9 < 0.03 * 2^61

	FE_CARRY; // Everything below 2^62, Carry precondition OK
}

// Precondition
// -------------
//   |f0|, |f2|, |f4|, |f6|, |f8|  <  1.65 * 2^26
//   |f1|, |f3|, |f5|, |f7|, |f9|  <  1.65 * 2^25
//
// Note: we could use fe_mul() for this, but this is significantly faster
void online_fe_sq(fe h, const fe f)
{
	i32 f0 = f[0]; i32 f1 = f[1]; i32 f2 = f[2]; i32 f3 = f[3]; i32 f4 = f[4];
	i32 f5 = f[5]; i32 f6 = f[6]; i32 f7 = f[7]; i32 f8 = f[8]; i32 f9 = f[9];
	i32 f0_2  = f0*2;   i32 f1_2  = f1*2;   i32 f2_2  = f2*2;   i32 f3_2 = f3*2;
	i32 f4_2  = f4*2;   i32 f5_2  = f5*2;   i32 f6_2  = f6*2;   i32 f7_2 = f7*2;
	i32 f5_38 = f5*38;  i32 f6_19 = f6*19;  i32 f7_38 = f7*38;
	i32 f8_19 = f8*19;  i32 f9_38 = f9*38;
	// |f0_2| , |f2_2| , |f4_2| , |f6_2| , |f8_2|  <  1.65 * 2^27
	// |f1_2| , |f3_2| , |f5_2| , |f7_2| , |f9_2|  <  1.65 * 2^26
	// |f5_38|, |f6_19|, |f7_38|, |f8_19|, |f9_38| <  2^31

	i64 t0 = f0  *(i64)f0    + f1_2*(i64)f9_38 + f2_2*(i64)f8_19
	       + f3_2*(i64)f7_38 + f4_2*(i64)f6_19 + f5  *(i64)f5_38;
	i64 t1 = f0_2*(i64)f1    + f2  *(i64)f9_38 + f3_2*(i64)f8_19
	       + f4  *(i64)f7_38 + f5_2*(i64)f6_19;
	i64 t2 = f0_2*(i64)f2    + f1_2*(i64)f1    + f3_2*(i64)f9_38
	       + f4_2*(i64)f8_19 + f5_2*(i64)f7_38 + f6  *(i64)f6_19;
	i64 t3 = f0_2*(i64)f3    + f1_2*(i64)f2    + f4  *(i64)f9_38
	       + f5_2*(i64)f8_19 + f6  *(i64)f7_38;
	i64 t4 = f0_2*(i64)f4    + f1_2*(i64)f3_2  + f2  *(i64)f2
	       + f5_2*(i64)f9_38 + f6_2*(i64)f8_19 + f7  *(i64)f7_38;
	i64 t5 = f0_2*(i64)f5    + f1_2*(i64)f4    + f2_2*(i64)f3
	       + f6  *(i64)f9_38 + f7_2*(i64)f8_19;
	i64 t6 = f0_2*(i64)f6    + f1_2*(i64)f5_2  + f2_2*(i64)f4
	       + f3_2*(i64)f3    + f7_2*(i64)f9_38 + f8  *(i64)f8_19;
	i64 t7 = f0_2*(i64)f7    + f1_2*(i64)f6    + f2_2*(i64)f5
	       + f3_2*(i64)f4    + f8  *(i64)f9_38;
	i64 t8 = f0_2*(i64)f8    + f1_2*(i64)f7_2  + f2_2*(i64)f6
	       + f3_2*(i64)f5_2  + f4  *(i64)f4    + f9  *(i64)f9_38;
	i64 t9 = f0_2*(i64)f9    + f1_2*(i64)f8    + f2_2*(i64)f7
	       + f3_2*(i64)f6    + f4  *(i64)f5_2;
	// t0 < 0.67 * 2^61
	// t1 < 0.41 * 2^61
	// t2 < 0.52 * 2^61
	// t3 < 0.32 * 2^61
	// t4 < 0.38 * 2^61
	// t5 < 0.22 * 2^61
	// t6 < 0.23 * 2^61
	// t7 < 0.13 * 2^61
	// t8 < 0.09 * 2^61
	// t9 < 0.03 * 2^61

	FE_CARRY;
}


// Returns 1 if equal, 0 if not equal
int online_fe_isequal(const fe f, const fe g)
{
	u8 fs[32];
	u8 gs[32];
	online_fe_tobytes(fs, f);
	online_fe_tobytes(gs, g);
	int isdifferent = online_crypto_verify32(fs, gs);
	WIPE_BUFFER(fs);
	WIPE_BUFFER(gs);
	return 1 + isdifferent;
}

// Inverse square root.
// Returns true if x is a square, false otherwise.
// After the call:
//   isr = sqrt(1/x)        if x is a non-zero square.
//   isr = sqrt(sqrt(-1)/x) if x is not a square.
//   isr = 0                if x is zero.
// We do not guarantee the sign of the square root.
//
// Notes:
// Let quartic = x^((p-1)/4)
//
// x^((p-1)/2) = chi(x)
// quartic^2   = chi(x)
// quartic     = sqrt(chi(x))
// quartic     = 1 or -1 or sqrt(-1) or -sqrt(-1)
//
// Note that x is a square if quartic is 1 or -1
// There are 4 cases to consider:
//
// if   quartic         = 1  (x is a square)
// then x^((p-1)/4)     = 1
//      x^((p-5)/4) * x = 1
//      x^((p-5)/4)     = 1/x
//      x^((p-5)/8)     = sqrt(1/x) or -sqrt(1/x)
//
// if   quartic                = -1  (x is a square)
// then x^((p-1)/4)            = -1
//      x^((p-5)/4) * x        = -1
//      x^((p-5)/4)            = -1/x
//      x^((p-5)/8)            = sqrt(-1)   / sqrt(x)
//      x^((p-5)/8) * sqrt(-1) = sqrt(-1)^2 / sqrt(x)
//      x^((p-5)/8) * sqrt(-1) = -1/sqrt(x)
//      x^((p-5)/8) * sqrt(-1) = -sqrt(1/x) or sqrt(1/x)
//
// if   quartic         = sqrt(-1)  (x is not a square)
// then x^((p-1)/4)     = sqrt(-1)
//      x^((p-5)/4) * x = sqrt(-1)
//      x^((p-5)/4)     = sqrt(-1)/x
//      x^((p-5)/8)     = sqrt(sqrt(-1)/x) or -sqrt(sqrt(-1)/x)
//
// Note that the product of two non-squares is always a square:
//   For any non-squares a and b, chi(a) = -1 and chi(b) = -1.
//   Since chi(x) = x^((p-1)/2), chi(a)*chi(b) = chi(a*b) = 1.
//   Therefore a*b is a square.
//
//   Since sqrt(-1) and x are both non-squares, their product is a
//   square, and we can compute their square root.
//
// if   quartic                = -sqrt(-1)  (x is not a square)
// then x^((p-1)/4)            = -sqrt(-1)
//      x^((p-5)/4) * x        = -sqrt(-1)
//      x^((p-5)/4)            = -sqrt(-1)/x
//      x^((p-5)/8)            = sqrt(-sqrt(-1)/x)
//      x^((p-5)/8)            = sqrt( sqrt(-1)/x) * sqrt(-1)
//      x^((p-5)/8) * sqrt(-1) = sqrt( sqrt(-1)/x) * sqrt(-1)^2
//      x^((p-5)/8) * sqrt(-1) = sqrt( sqrt(-1)/x) * -1
//      x^((p-5)/8) * sqrt(-1) = -sqrt(sqrt(-1)/x) or sqrt(sqrt(-1)/x)
int online_invsqrt(fe isr, const fe x)
{
	fe t0, t1, t2;

	// t0 = x^((p-5)/8)
	// Can be achieved with a simple double & add ladder,
	// but it would be slower.
	online_fe_sq(t0, x);
	online_fe_sq(t1,t0);                     online_fe_sq(t1, t1);    online_fe_mul(t1, x, t1);
	online_fe_mul(t0, t0, t1);
	online_fe_sq(t0, t0);                                      online_fe_mul(t0, t1, t0);
	online_fe_sq(t1, t0);  FOR (i, 1,   5) { online_fe_sq(t1, t1); }  online_fe_mul(t0, t1, t0);
	online_fe_sq(t1, t0);  FOR (i, 1,  10) { online_fe_sq(t1, t1); }  online_fe_mul(t1, t1, t0);
	online_fe_sq(t2, t1);  FOR (i, 1,  20) { online_fe_sq(t2, t2); }  online_fe_mul(t1, t2, t1);
	online_fe_sq(t1, t1);  FOR (i, 1,  10) { online_fe_sq(t1, t1); }  online_fe_mul(t0, t1, t0);
	online_fe_sq(t1, t0);  FOR (i, 1,  50) { online_fe_sq(t1, t1); }  online_fe_mul(t1, t1, t0);
	online_fe_sq(t2, t1);  FOR (i, 1, 100) { online_fe_sq(t2, t2); }  online_fe_mul(t1, t2, t1);
	online_fe_sq(t1, t1);  FOR (i, 1,  50) { online_fe_sq(t1, t1); }  online_fe_mul(t0, t1, t0);
	online_fe_sq(t0, t0);  FOR (i, 1,   2) { online_fe_sq(t0, t0); }  online_fe_mul(t0, t0, x);

	// quartic = x^((p-1)/4)
	i32 *quartic = t1;
	online_fe_sq (quartic, t0);
	online_fe_mul(quartic, quartic, x);

	i32 *check = t2;
	online_fe_0  (check);          int z0 = online_fe_isequal(x      , check);
	online_fe_1  (check);          int p1 = online_fe_isequal(quartic, check);
	online_fe_neg(check, check );  int m1 = online_fe_isequal(quartic, check);
	online_fe_neg(check, online_sqrtm1);  int ms = online_fe_isequal(quartic, check);

	// if quartic == -1 or sqrt(-1)
	// then  isr = x^((p-1)/4) * sqrt(-1)
	// else  isr = x^((p-1)/4)
	online_fe_mul(isr, t0, online_sqrtm1);
	online_fe_ccopy(isr, t0, 1 - (m1 | ms));

	WIPE_BUFFER(t0);
	WIPE_BUFFER(t1);
	WIPE_BUFFER(t2);
	return p1 | m1 | z0;
}

// Inverse in terms of inverse square root.
// Requires two additional squarings to get rid of the sign.
//
//   1/x = x * (+invsqrt(x^2))^2
//       = x * (-invsqrt(x^2))^2
//
// A fully optimised exponentiation by p-1 would save 6 field
// multiplications, but it would require more code.
void online_fe_invert(fe out, const fe x)
{
	fe tmp;
	online_fe_sq(tmp, x);
	online_invsqrt(tmp, tmp);
	online_fe_sq(tmp, tmp);
	online_fe_mul(out, tmp, x);
	WIPE_BUFFER(tmp);
}

// trim a scalar for scalar multiplication
void online_crypto_eddsa_trim_scalar(u8 out[32], const u8 in[32])
{
	COPY(out, in, 32);
	out[ 0] &= 248;
	out[31] &= 127;
	out[31] |= 64;
}

// get bit from scalar at position i
int online_scalar_bit(const u8 s[32], int i)
{
	if (i < 0) { return 0; } // handle -1 for sliding windows
	return (s[i>>3] >> (i&7)) & 1;
}

///////////////
/// X-25519 /// Taken from SUPERCOP's ref10 implementation.
///////////////
void online_scalarmult(u8 q[32], const u8 scalar[32], const u8 p[32],
                       int nb_bits)
{
	// computes the scalar product
	fe x1;
	online_fe_frombytes(x1, p);

	// computes the actual scalar product (the result is in x2 and z2)
	fe x2, z2, x3, z3, t0, t1;
	// Montgomery ladder
	// In projective coordinates, to avoid divisions: x = X / Z
	// We don't care about the y coordinate, it's only 1 bit of information
	online_fe_1(x2);        online_fe_0(z2); // "zero" point
	online_fe_copy(x3, x1); online_fe_1(z3); // "one"  point
	int swap = 0;
	for (int pos = nb_bits-1; pos >= 0; --pos) {
		// constant time conditional swap before ladder step
		int b = online_scalar_bit(scalar, pos);
		swap ^= b; // xor trick avoids swapping at the end of the loop
		online_fe_cswap(x2, x3, swap);
		online_fe_cswap(z2, z3, swap);
		swap = b;  // anticipates one last swap after the loop

		// Montgomery ladder step: replaces (P2, P3) by (P2*2, P2+P3)
		// with differential addition
		online_fe_sub(t0, x3, z3);
		online_fe_sub(t1, x2, z2);
		online_fe_add(x2, x2, z2);
		online_fe_add(z2, x3, z3);
		online_fe_mul(z3, t0, x2);
		online_fe_mul(z2, z2, t1);
		online_fe_sq (t0, t1    );
		online_fe_sq (t1, x2    );
		online_fe_add(x3, z3, z2);
		online_fe_sub(z2, z3, z2);
		online_fe_mul(x2, t1, t0);
		online_fe_sub(t1, t1, t0);
		online_fe_sq (z2, z2    );
		online_fe_mul_small(z3, t1, 121666);
		online_fe_sq (x3, x3    );
		online_fe_add(t0, t0, z3);
		online_fe_mul(z3, x1, z2);
		online_fe_mul(z2, t1, t0);
	}
	// last swap is necessary to compensate for the xor trick
	// Note: after this swap, P3 == P2 + P1.
	online_fe_cswap(x2, x3, swap);
	online_fe_cswap(z2, z3, swap);

	// normalises the coordinates: x == X / Z
	online_fe_invert(z2, z2);
	online_fe_mul(x2, x2, z2);
	online_fe_tobytes(q, x2);

	WIPE_BUFFER(x1);
	WIPE_BUFFER(x2);  WIPE_BUFFER(z2);  WIPE_BUFFER(t0);
	WIPE_BUFFER(x3);  WIPE_BUFFER(z3);  WIPE_BUFFER(t1);
}

void online_crypto_x25519(u8       raw_shared_secret[32],
                   const u8 your_secret_key  [32],
                   const u8 their_public_key [32])
{
	// restrict the possible scalar values
	u8 e[32];
	online_crypto_eddsa_trim_scalar(e, your_secret_key);
	online_scalarmult(raw_shared_secret, e, their_public_key, 255);
	WIPE_BUFFER(e);
}

static const u8 online_base_point[32] = {9};

void online_crypto_x25519_public_key(u8       public_key[32],
                              const u8 secret_key[32])
{
	online_crypto_x25519(public_key, secret_key, online_base_point);
}


///////////////
/// Ed25519 ///
///////////////

// Point (group element, ge) in a twisted Edwards curve,
// in extended projective coordinates.
// ge        : x  = X/Z, y  = Y/Z, T  = XY/Z
// ge_cached : Yp = X+Y, Ym = X-Y, T2 = T*D2
// ge_precomp: Z  = 1
typedef struct { fe X;  fe Y;  fe Z; fe T;  } ge;
typedef struct { fe Yp; fe Ym; fe Z; fe T2; } ge_cached;
typedef struct { fe Yp; fe Ym;       fe T2; } ge_precomp;


// Incremental sliding windows (left to right)
// Based on Roberto Maria Avanzi[2005]
typedef struct {
	i16 next_index; // position of the next signed digit
	i8  next_digit; // next signed digit (odd number below 2^window_width)
	u8  next_check; // point at which we must check for a new window
} slide_ctx;


#define P_W_WIDTH 3 // Affects the size of the stack
#define B_W_WIDTH 5 // Affects the size of the binary
#define P_W_SIZE  (1<<(P_W_WIDTH-2))


/////////////////////////////////////////////
/// Dirty ephemeral public key generation ///
/////////////////////////////////////////////

// Those functions generates a public key, *without* clearing the
// cofactor.  Sending that key over the network leaks 3 bits of the
// private key.  Use only to generate ephemeral keys that will be hidden
// with crypto_curve_to_hidden().
//
// The public key is otherwise compatible with crypto_x25519(), which
// properly clears the cofactor.
//
// Note that the distribution of the resulting public keys is almost
// uniform.  Flipping the sign of the v coordinate (not provided by this
// function), covers the entire key space almost perfectly, where
// "almost" means a 2^-128 bias (undetectable).  This uniformity is
// needed to ensure the proper randomness of the resulting
// representatives (once we apply crypto_curve_to_hidden()).
//
// Recall that Curve25519 has order C = 2^255 + e, with e < 2^128 (not
// to be confused with the prime order of the main subgroup, L, which is
// 8 times less than that).
//
// Generating all points would require us to multiply a point of order C
// (the base point plus any point of order 8) by all scalars from 0 to
// C-1.  Clamping limits us to scalars between 2^254 and 2^255 - 1. But
// by negating the resulting point at random, we also cover scalars from
// -2^255 + 1 to -2^254 (which modulo C is congruent to e+1 to 2^254 + e).
//
// In practice:
// - Scalars from 0         to e + 1     are never generated
// - Scalars from 2^255     to 2^255 + e are never generated
// - Scalars from 2^254 + 1 to 2^254 + e are generated twice
//
// Since e < 2^128, detecting this bias requires observing over 2^100
// representatives from a given source (this will never happen), *and*
// recovering enough of the private key to determine that they do, or do
// not, belong to the biased set (this practically requires solving
// discrete logarithm, which is conjecturally intractable).
//
// In practice, this means the bias is impossible to detect.


///////////////////////
/// Scalar division ///
///////////////////////


////////////////////////////////
/// Authenticated encryption ///
////////////////////////////////
void online_lock_auth(u8 mac[16], const u8  auth_key[32],
                      const u8 *ad         , size_t ad_size,
                      const u8 *cipher_text, size_t text_size)
{
	u8 sizes[16]; // Not secret, not wiped
	online_store64_le(sizes + 0, ad_size);
	online_store64_le(sizes + 8, text_size);
	crypto_poly1305_ctx poly_ctx;           // auto wiped...
	online_crypto_poly1305_init  (&poly_ctx, auth_key);
	online_crypto_poly1305_update(&poly_ctx, ad         , ad_size);
	online_crypto_poly1305_update(&poly_ctx, online_zero       , online_gap(ad_size, 16));
	online_crypto_poly1305_update(&poly_ctx, cipher_text, text_size);
	online_crypto_poly1305_update(&poly_ctx, online_zero       , online_gap(text_size, 16));
	online_crypto_poly1305_update(&poly_ctx, sizes      , 16);
	online_crypto_poly1305_final (&poly_ctx, mac); // ...here
}

void online_crypto_aead_init_x(crypto_aead_ctx *ctx,
                        u8 const key[32], const u8 nonce[24])
{
	online_crypto_chacha20_h(ctx->key, key, nonce);
	COPY(ctx->nonce, nonce + 16, 8);
	ctx->counter = 0;
}


void online_crypto_aead_write(crypto_aead_ctx *ctx, u8 *cipher_text, u8 mac[16],
                       const u8 *ad,         size_t ad_size,
                       const u8 *plain_text, size_t text_size)
{
	u8 auth_key[64]; // the last 32 bytes are used for rekeying.
	online_crypto_chacha20_djb(auth_key, 0, 64, ctx->key, ctx->nonce, ctx->counter);
	online_crypto_chacha20_djb(cipher_text, plain_text, text_size,
	                    ctx->key, ctx->nonce, ctx->counter + 1);
	online_lock_auth(mac, auth_key, ad, ad_size, cipher_text, text_size);
	COPY(ctx->key, auth_key + 32, 32);
	WIPE_BUFFER(auth_key);
}

int online_crypto_aead_read(crypto_aead_ctx *ctx, u8 *plain_text, const u8 mac[16],
                     const u8 *ad,          size_t ad_size,
                     const u8 *cipher_text, size_t text_size)
{
	u8 auth_key[64]; // the last 32 bytes are used for rekeying.
	u8 real_mac[16];
	online_crypto_chacha20_djb(auth_key, 0, 64, ctx->key, ctx->nonce, ctx->counter);
	online_lock_auth(real_mac, auth_key, ad, ad_size, cipher_text, text_size);
	int mismatch = online_crypto_verify16(mac, real_mac);
	if (!mismatch) {
		online_crypto_chacha20_djb(plain_text, cipher_text, text_size,
		                    ctx->key, ctx->nonce, ctx->counter + 1);
		COPY(ctx->key, auth_key + 32, 32);
	}
	WIPE_BUFFER(auth_key);
	WIPE_BUFFER(real_mac);
	return mismatch;
}

void online_crypto_aead_lock(u8 *cipher_text, u8 mac[16], const u8 key[32],
                      const u8  nonce[24], const u8 *ad, size_t ad_size,
                      const u8 *plain_text, size_t text_size)
{
	crypto_aead_ctx ctx;
	online_crypto_aead_init_x(&ctx, key, nonce);
	online_crypto_aead_write(&ctx, cipher_text, mac, ad, ad_size,
	                  plain_text, text_size);
	online_crypto_wipe(&ctx, sizeof(ctx));
}

int online_crypto_aead_unlock(u8 *plain_text, const u8  mac[16], const u8 key[32],
                       const u8 nonce[24], const u8 *ad, size_t ad_size,
                       const u8 *cipher_text, size_t text_size)
{
	crypto_aead_ctx ctx;
	online_crypto_aead_init_x(&ctx, key, nonce);
	int mismatch = online_crypto_aead_read(&ctx, plain_text, mac, ad, ad_size,
	                                cipher_text, text_size);
	online_crypto_wipe(&ctx, sizeof(ctx));
	return mismatch;
}


/* ---------- client/netplay.c */

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

NETPLAY.C: see netplay.h, and ../PROTOCOL.md for the wire format. */


enum
{
	VERSION = 1,
	HELLO = 1, CHALLENGE, ENTER, ENTERED, ERROR_, KEEP, STATE, LEAVE, RELAY, RELAYED, DIRECT,

	HELLO_SIZE = 64, CHALLENGE_SIZE = 34, ENTER_SIZE = 97, ENTERED_SIZE = 30, ERROR_SIZE = 13,
	KEEP_SIZE = 36, STATE_SIZE = 13, STATE_PEER_SIZE = 46, LEAVE_SIZE = 20,

	/* sealed: source, destination, counter, tag; then the ciphertext */
	SEAL_AD = 10, SEAL_SIZE = SEAL_AD + 16,
	RELAY_HEADER = 21, RELAYED_HEADER = 5, DIRECT_HEADER = 4,

	/* sealed messages' kinds, each followed by the acknowledgements */
	PING = 0, PONG, UNRELIABLE, RELIABLE, ACKNOWLEDGE, BYE,
	INNER_HEADER = 7,

	IDLE = 0, ENTERING, IN_ROOM,

	ENTER_TIMEOUT = 10000, ASK_INTERVAL = 500, KEEP_INTERVAL = 2000, SERVER_TIMEOUT = 20000,
	PEER_TIMEOUT = 10000, DIRECT_TIMEOUT = 3000,
	PROBE_INTERVAL = 250, PROBE_TIME = 10000, SLOW_PROBE_INTERVAL = 5000, PING_INTERVAL = 1000,
	DATAGRAMS_PER_POLL = 64
};

typedef char window_fits_acknowledgement_bits[NP_WINDOW >= 1 && NP_WINDOW <= 32 ? 1 : -1];

/* 32 characters: no I, O, 0 or 1 to misread off a television */
static const char online_alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static const char online_key_label[] = "hxnp1 keys";

/* ---------- bytes */

void online_put16(uint8_t *to, uint16_t value)
{
	to[0] = (uint8_t)value;
	to[1] = (uint8_t)(value >> 8);
}

void online_put32(uint8_t *to, uint32_t value)
{
	online_put16(to, (uint16_t)value);
	online_put16(to + 2, (uint16_t)(value >> 16));
}

uint16_t online_get16(const uint8_t *from)
{
	return (uint16_t)(from[0] | from[1] << 8);
}

uint32_t online_get32(const uint8_t *from)
{
	return (uint32_t)online_get16(from) | (uint32_t)online_get16(from + 2) << 16;
}

int online_same_address(const np_address *a, const np_address *b)
{
	return a->port == b->port && !memcmp(a->ip, b->ip, 4);
}

uint32_t online_now_of(const netplay *net)
{
	return net->config.platform.milliseconds(net->config.platform.user);
}

uint8_t *online_begin(netplay *net, int type, int size)
{
	memset(net->packet, 0, (size_t)size);
	net->packet[0] = 'H';
	net->packet[1] = 'X';
	net->packet[2] = VERSION;
	net->packet[3] = (uint8_t)type;
	return net->packet;
}

void online_transmit(netplay *net, const np_address *to, int size)
{
	net->config.platform.send(net->config.platform.user, to, net->packet, size);
}

/* ---------- the code */

int online_code_value(char character)
{
	int index;

	if (character >= 'a' && character <= 'z')
		character = (char)(character - 'a' + 'A');
	for (index = 0; index < 32; index++)
	{
		if (online_alphabet[index] == character)
			return index;
	}
	return -1;
}

/* The first four characters name the room; the server is never told the other
eight. What it holds instead (the verifier) and what goes into the consoles'
keys both come out of Argon2, so that guessing the eight is slow. */
void online_stretch_code(netplay *net, const char *characters, void *work)
{
	crypto_argon2_config config;
	crypto_argon2_inputs inputs;
	uint8_t salt[16], secret[8], output[48];

	memset(salt, 0, sizeof(salt));
	memcpy(salt, "hxnp1", 5);
	memcpy(salt + 5, characters, 4);
	online_put32(salt + 9, net->config.title);
	memcpy(secret, characters + 4, 8);
	memcpy(net->room, characters, 4);

	config.algorithm = CRYPTO_ARGON2_ID;
	config.nb_blocks = NP_WORK_SIZE / 1024;
	config.nb_passes = 3;
	config.nb_lanes = 1;
	inputs.pass = secret;
	inputs.salt = salt;
	inputs.pass_size = sizeof(secret);
	inputs.salt_size = sizeof(salt);
	online_crypto_argon2(output, sizeof(output), work, config, inputs, online_crypto_argon2_no_extras);
	memcpy(net->join_secret, output, 32);
	memcpy(net->verifier, output + 32, 16);
	online_crypto_wipe(secret, sizeof(secret));
	online_crypto_wipe(output, sizeof(output));
}

int online_start(netplay *net, const np_config *config)
{
	const np_platform *platform = &config->platform;

	memset(net, 0, sizeof(*net));
	if (!platform->milliseconds || !platform->random || !platform->send || !platform->receive)
		return 0;
	net->config = *config;
	if (!platform->random(platform->user, net->secret_key, 32) || !platform->random(platform->user, net->nonce, 8))
		return 0;
	online_crypto_x25519_public_key(net->public_key, net->secret_key);
	return 1;
}

void online_enter(netplay *net)
{
	net->state = ENTERING;
	net->started = online_now_of(net);
	net->asked = net->started - ASK_INTERVAL;
}

int online_np_host(netplay *net, const np_config *config, void *work, char code[NP_CODE_SIZE])
{
	uint8_t bytes[12];
	char characters[12];
	int index, at = 0;

	if (config->players < 2 || config->players > NP_MAX_PEERS + 1 || !online_start(net, config))
		return 0;
	if (!config->platform.random(config->platform.user, bytes, sizeof(bytes)))
		return 0;
	for (index = 0; index < 12; index++)
	{
		characters[index] = online_alphabet[bytes[index] & 31];
		if (index == 4 || index == 8)
			code[at++] = '-';
		code[at++] = characters[index];
	}
	code[at] = 0;
	net->hosting = 1;
	online_stretch_code(net, characters, work);
	online_enter(net);
	return 1;
}

int online_np_join(netplay *net, const np_config *config, void *work, const char *code)
{
	char characters[12];
	int count = 0, value;

	for (; *code; code++)
	{
		if (*code == '-' || *code == ' ')
			continue;
		value = online_code_value(*code);
		if (value < 0 || count == 12)
			return 0;
		characters[count++] = online_alphabet[value];
	}
	if (count != 12 || !online_start(net, config))
		return 0;
	online_stretch_code(net, characters, work);
	online_enter(net);
	return 1;
}

/* ---------- peers */

np_peer *online_find_peer(netplay *net, int slot)
{
	int index;

	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];

		if (peer->used && !peer->dead && peer->slot == slot)
			return peer;
	}
	return NULL;
}

void online_lose_peer(np_peer *peer)
{
	peer->dead = 1;
	peer->left_due = peer->joined;
	peer->joined = 0;
	/* (the public key stays: the same one is not taken a second time) */
	online_crypto_wipe(peer->send_key, 32);
	online_crypto_wipe(peer->receive_key, 32);
}

/* Both keys go in with the shared secret, and so does what only holders of
the whole code know: a server that swapped the public keys for its own would
derive different keys from both consoles. */
void online_agree_keys(netplay *net, np_peer *peer)
{
	crypto_blake2b_ctx hash;
	uint8_t shared[32], keys[64], title[4];
	int first = net->slot < peer->slot;

	online_crypto_x25519(shared, net->secret_key, peer->public_key);
	online_put32(title, net->config.title);
	online_crypto_blake2b_init(&hash, 64);
	online_crypto_blake2b_update(&hash, (const uint8_t *)online_key_label, sizeof(online_key_label) - 1);
	online_crypto_blake2b_update(&hash, shared, 32);
	online_crypto_blake2b_update(&hash, net->join_secret, 32);
	online_crypto_blake2b_update(&hash, first ? net->public_key : peer->public_key, 32);
	online_crypto_blake2b_update(&hash, first ? peer->public_key : net->public_key, 32);
	online_crypto_blake2b_update(&hash, (const uint8_t *)net->room, 4);
	online_crypto_blake2b_update(&hash, title, 4);
	online_crypto_blake2b_final(&hash, keys);
	memcpy(peer->send_key, first ? keys : keys + 32, 32);
	memcpy(peer->receive_key, first ? keys + 32 : keys, 32);
	online_crypto_wipe(shared, sizeof(shared));
	online_crypto_wipe(keys, sizeof(keys));
}

/* size bytes of net->plain from INNER_HEADER on; to is NULL for the relay */
void online_send_sealed(netplay *net, np_peer *peer, int kind, int size, const np_address *to)
{
	int header = to ? DIRECT_HEADER : RELAY_HEADER;
	uint8_t *packet = online_begin(net, to ? DIRECT : RELAY, header + SEAL_SIZE), *online_sealed = packet + header;
	uint8_t nonce[24];
	uint32_t bits = 0;
	int index;

	for (index = 0; index < NP_WINDOW; index++)
	{
		uint16_t sequence = (uint16_t)(peer->receive_next + index);
		const np_message *message = &peer->incoming[sequence % NP_WINDOW];

		if (message->used && message->sequence == sequence)
			bits |= (uint32_t)1 << index;
	}
	net->plain[0] = (uint8_t)kind;
	online_put16(net->plain + 1, peer->receive_next);
	online_put32(net->plain + 3, bits);
	peer->acknowledge_due = 0;

	if (!to)
	{
		memcpy(packet + 4, net->token, 16);
		packet[20] = peer->slot;
	}
	net->send_counter++;
	online_sealed[0] = (uint8_t)net->slot;
	online_sealed[1] = peer->slot;
	online_put32(online_sealed + 2, (uint32_t)net->send_counter);
	online_put32(online_sealed + 6, (uint32_t)(net->send_counter >> 32));
	memset(nonce, 0, sizeof(nonce));
	memcpy(nonce, online_sealed + 2, 8);
	online_crypto_aead_lock(online_sealed + SEAL_SIZE, online_sealed + SEAL_AD, peer->send_key, nonce, online_sealed, SEAL_AD,
		net->plain, (size_t)(INNER_HEADER + size));
	online_transmit(net, to ? to : &net->config.server, header + SEAL_SIZE + INNER_HEADER + size);
}

static const np_address *online_path_of(const np_peer *peer)
{
	return peer->direct ? &peer->path : NULL;
}

void online_send_ping(netplay *net, np_peer *peer, uint32_t now, const np_address *to)
{
	online_put32(net->plain + INNER_HEADER, now);
	online_send_sealed(net, peer, PING, 4, to);
}

void online_send_message(netplay *net, np_peer *peer, np_message *message, uint32_t now)
{
	message->sent = now;
	if (message->tries < 255)
		message->tries++;
	online_put16(net->plain + INNER_HEADER, message->sequence);
	memcpy(net->plain + INNER_HEADER + 2, message->data, message->size);
	online_send_sealed(net, peer, RELIABLE, 2 + message->size, online_path_of(peer));
}

void online_take_acknowledgements(np_peer *peer, uint16_t next, uint32_t bits)
{
	int index;

	/* (one that claims what was never sent is ignored) */
	if ((uint16_t)(next - peer->remote_next) <= (uint16_t)(peer->send_next - peer->remote_next))
		peer->remote_next = next;
	for (index = 0; index < NP_WINDOW; index++)
	{
		np_message *message = &peer->outgoing[index];
		uint16_t ahead = (uint16_t)(message->sequence - next);

		if (message->used && ((int16_t)ahead < 0 || (ahead < 32 && (bits >> ahead & 1))))
			message->used = 0;
	}
}

int online_already_received(np_peer *peer, uint64_t counter)
{
	uint64_t behind;

	if (counter > peer->receive_counter)
	{
		uint64_t ahead = counter - peer->receive_counter;

		peer->replay = ahead < 64 ? peer->replay << ahead | 1 : 1;
		peer->receive_counter = counter;
		return 0;
	}
	behind = peer->receive_counter - counter;
	if (behind >= 64 || (peer->replay >> behind & 1))
		return 1;
	peer->replay |= (uint64_t)1 << behind;
	return 0;
}

/* from is NULL when it came through the relay. Nonzero for an event. */
int online_receive_sealed(netplay *net, const uint8_t *online_sealed, int size, const np_address *from, np_event *event)
{
	uint32_t now = online_now_of(net);
	uint8_t nonce[24];
	np_peer *peer;
	uint8_t *body = net->plain + INNER_HEADER;
	int kind;

	if (size < SEAL_SIZE + INNER_HEADER || online_sealed[1] != net->slot)
		return 0;
	peer = online_find_peer(net, online_sealed[0]);
	if (!peer)
		return 0;
	memset(nonce, 0, sizeof(nonce));
	memcpy(nonce, online_sealed + 2, 8);
	size -= SEAL_SIZE;
	if (online_crypto_aead_unlock(net->plain, online_sealed + SEAL_AD, peer->receive_key, nonce, online_sealed, SEAL_AD,
		online_sealed + SEAL_SIZE, (size_t)size))
		return 0;
	if (online_already_received(peer, (uint64_t)online_get32(online_sealed + 6) << 32 | online_get32(online_sealed + 2)))
		return 0;

	kind = net->plain[0];
	size -= INNER_HEADER;
	peer->heard = now;
	if (from && peer->direct && online_same_address(from, &peer->path))
		peer->direct_heard = now;
	online_take_acknowledgements(peer, online_get16(net->plain + 1), online_get32(net->plain + 3));

	if (kind == PING && size == 4)
	{
		/* back the way it came, which is what proves a way works */
		online_send_sealed(net, peer, PONG, 4, from);
		/* An address the server did not know of: a router that gives its
		console another port for each destination. Only this end can find out
		whether it works both ways, by asking there itself. */
		if (from && !peer->direct)
			online_send_ping(net, peer, now, from);
	}
	else if (kind == PONG && size == 4)
	{
		uint32_t rtt = now - online_get32(body);

		if (rtt < PEER_TIMEOUT)
			peer->rtt = peer->rtt ? (peer->rtt * 7 + rtt) / 8 : rtt;
		if (from && !peer->direct)
		{
			peer->direct = 1;
			peer->path = *from;
			peer->direct_heard = now;
		}
	}
	else if (kind == RELIABLE && size >= 2 && size <= 2 + NP_MAX_MESSAGE)
	{
		uint16_t sequence = online_get16(body);

		if ((uint16_t)(sequence - peer->receive_next) < NP_WINDOW)
		{
			np_message *message = &peer->incoming[sequence % NP_WINDOW];

			if (!message->used)
			{
				message->used = 1;
				message->sequence = sequence;
				message->size = (uint16_t)(size - 2);
				memcpy(message->data, body + 2, message->size);
			}
		}
		peer->acknowledge_due = 1;
	}
	else if (kind == BYE)
	{
		online_lose_peer(peer);
		return 0;
	}

	if (!peer->joined)
	{
		peer->joined = 1;
		event->type = NP_EVENT_PEER_JOINED;
		event->peer = peer->slot;
		return 1;
	}
	if (kind == UNRELIABLE && size <= NP_MAX_MESSAGE)
	{
		/* (its own copy, so that the game can answer while it reads it) */
		memcpy(net->delivered, body, (size_t)size);
		event->type = NP_EVENT_MESSAGE;
		event->peer = peer->slot;
		event->data = net->delivered;
		event->size = size;
		return 1;
	}
	return 0;
}

/* ---------- the server */

void online_send_enter(netplay *net)
{
	uint8_t *packet;

	if (!net->have_cookie)
	{
		packet = online_begin(net, HELLO, HELLO_SIZE);
		memcpy(packet + 4, net->nonce, 8);
		online_transmit(net, &net->config.server, HELLO_SIZE);
		return;
	}
	packet = online_begin(net, ENTER, ENTER_SIZE);
	memcpy(packet + 4, net->nonce, 8);
	memcpy(packet + 12, net->cookie, 16);
	packet[28] = net->hosting ? 1 : 2;
	packet[29] = net->config.relay_only ? 1 : 0;
	online_put32(packet + 30, net->config.title);
	online_put32(packet + 34, net->config.build);
	memcpy(packet + 38, net->room, 4);
	memcpy(packet + 42, net->verifier, 16);
	memcpy(packet + 58, net->public_key, 32);
	memcpy(packet + 90, net->config.local.ip, 4);
	online_put16(packet + 94, net->config.local.port);
	packet[96] = (uint8_t)net->config.players;
	online_transmit(net, &net->config.server, ENTER_SIZE);
}

void online_send_keep(netplay *net, uint32_t now)
{
	uint8_t *packet = online_begin(net, KEEP, KEEP_SIZE);

	net->kept = now;
	memcpy(packet + 4, net->cookie, 16);
	memcpy(packet + 20, net->token, 16);
	online_transmit(net, &net->config.server, KEEP_SIZE);
}

void online_read_address(np_address *address, const uint8_t *from)
{
	memcpy(address->ip, from, 4);
	address->port = online_get16(from + 4);
}

void online_receive_state(netplay *net, const uint8_t *packet, int size, uint32_t now)
{
	int count = packet[12], index, other;

	if (size < STATE_SIZE + count * STATE_PEER_SIZE)
		return;
	net->stated = now;
	net->server_lost = 0;
	/* Only ever adds: a peer that leaves says so itself or goes quiet, so
	losing the server does not end a game between two that reach each other. */
	for (index = 0; index < count; index++)
	{
		const uint8_t *entry = packet + STATE_SIZE + index * STATE_PEER_SIZE;
		np_peer *known = NULL, *room = NULL, *occupant;

		if (entry[0] == net->slot)
			continue;
		for (other = 0; other < NP_MAX_PEERS; other++)
		{
			np_peer *peer = &net->peers[other];

			if (peer->used && !memcmp(peer->public_key, entry + 2, 32))
				known = peer;
			else if (!room && (!peer->used || (peer->dead && !peer->left_due)))
				room = peer;
		}
		if (!known)
		{
			occupant = online_find_peer(net, entry[0]);
			if (occupant)
			{
				/* somebody new in its place: added by the next STATE */
				online_lose_peer(occupant);
				continue;
			}
			if (!room)
				continue;
			known = room;
			memset(known, 0, sizeof(*known));
			known->used = 1;
			known->slot = entry[0];
			memcpy(known->public_key, entry + 2, 32);
			known->added = known->heard = now;
			known->pinged = now - PROBE_INTERVAL;
			online_agree_keys(net, known);
		}
		online_read_address(&known->outside, entry + 34);
		online_read_address(&known->inside, entry + 40);
	}
}

int online_receive_server(netplay *net, const uint8_t *packet, int size, np_event *event)
{
	uint32_t now = online_now_of(net);

	if (packet[3] == RELAYED)
	{
		if (net->state != IN_ROOM || size <= RELAYED_HEADER || packet[4] != packet[RELAYED_HEADER])
			return 0;
		return online_receive_sealed(net, packet + RELAYED_HEADER, size - RELAYED_HEADER, NULL, event);
	}
	/* the rest repeat a number only the server was told */
	if (size < 12 || memcmp(packet + 4, net->nonce, 8))
		return 0;
	if (packet[3] == CHALLENGE && size >= CHALLENGE_SIZE)
	{
		memcpy(net->cookie, packet + 12, 16);
		net->have_cookie = 1;
		if (net->state == ENTERING)
		{
			net->asked = now;
			online_send_enter(net);
		}
		else
			online_send_keep(net, now);
	}
	else if (packet[3] == ENTERED && size >= ENTERED_SIZE && net->state == ENTERING)
	{
		net->slot = packet[12];
		memcpy(net->token, packet + 14, 16);
		net->state = IN_ROOM;
		net->stated = now;
		online_send_keep(net, now);
		event->type = NP_EVENT_READY;
		return 1;
	}
	else if (packet[3] == ERROR_ && size >= ERROR_SIZE && net->state == ENTERING)
	{
		net->state = IDLE;
		event->type = NP_EVENT_FAILED;
		event->error = (np_error)packet[12];
		return 1;
	}
	else if (packet[3] == STATE && size >= STATE_SIZE && net->state == IN_ROOM)
		online_receive_state(net, packet, size, now);
	return 0;
}

/* ---------- each frame */

int online_real_address(const np_address *address)
{
	return address->port != 0;
}

void online_tend_peer(netplay *net, np_peer *peer, uint32_t now)
{
	int index;
	uint32_t interval;

	if (now - peer->heard > PEER_TIMEOUT)
	{
		online_lose_peer(peer);
		return;
	}
	if (peer->direct && now - peer->direct_heard > DIRECT_TIMEOUT)
	{
		/* the relay again, and look for a way through afresh */
		peer->direct = 0;
		peer->added = now;
	}

	if (peer->direct)
	{
		if (now - peer->pinged >= PING_INTERVAL)
		{
			peer->pinged = now;
			online_send_ping(net, peer, now, &peer->path);
		}
	}
	else
	{
		interval = now - peer->added < PROBE_TIME ? PROBE_INTERVAL : PING_INTERVAL;
		if (now - peer->pinged >= interval)
		{
			peer->pinged = now;
			if (interval == PROBE_INTERVAL || now % SLOW_PROBE_INTERVAL < PING_INTERVAL)
			{
				if (online_real_address(&peer->inside))
					online_send_ping(net, peer, now, &peer->inside);
				if (online_real_address(&peer->outside))
					online_send_ping(net, peer, now, &peer->outside);
			}
			online_send_ping(net, peer, now, NULL);
		}
	}

	for (index = 0; index < NP_WINDOW; index++)
	{
		np_message *message = &peer->outgoing[index];
		uint32_t wait = peer->rtt * 2 < 100 ? 100 : peer->rtt * 2;

		wait <<= message->tries > 4 ? 3 : message->tries > 1 ? message->tries - 1 : 0;
		if (message->used && now - message->sent >= (wait > 1000 ? 1000 : wait))
			online_send_message(net, peer, message, now);
	}
	if (peer->acknowledge_due)
		online_send_sealed(net, peer, ACKNOWLEDGE, 0, online_path_of(peer));
}

int online_np_poll(netplay *net, np_event *event)
{
	/* (its own buffer: net->packet is what replies are built in) */
	uint8_t datagram[1500];
	np_address from;
	uint32_t now;
	int index, count, size;

	memset(event, 0, sizeof(*event));
	if (net->state == IDLE)
		return 0;

	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];
		np_message *message = &peer->incoming[peer->receive_next % NP_WINDOW];

		if (peer->left_due)
		{
			peer->left_due = 0;
			event->type = NP_EVENT_PEER_LEFT;
			event->peer = peer->slot;
			return 1;
		}
		if (peer->used && peer->joined && message->used && message->sequence == peer->receive_next)
		{
			message->used = 0;
			peer->receive_next++;
			peer->acknowledge_due = 1;
			event->type = NP_EVENT_MESSAGE;
			event->peer = peer->slot;
			event->reliable = 1;
			event->data = message->data;
			event->size = message->size;
			return 1;
		}
	}

	for (count = 0; count < DATAGRAMS_PER_POLL; count++)
	{
		int happened = 0;

		size = net->config.platform.receive(net->config.platform.user, &from, datagram, sizeof(datagram));
		if (size <= 0)
			break;
		if (size < 4 || datagram[0] != 'H' || datagram[1] != 'X' || datagram[2] != VERSION)
			continue;
		if (online_same_address(&from, &net->config.server))
			happened = online_receive_server(net, datagram, size, event);
		else if (datagram[3] == DIRECT && net->state == IN_ROOM)
			happened = online_receive_sealed(net, datagram + DIRECT_HEADER, size - DIRECT_HEADER, &from, event);
		if (happened)
			return 1;
	}

	now = online_now_of(net);
	if (net->state == ENTERING)
	{
		if (now - net->started > ENTER_TIMEOUT)
		{
			net->state = IDLE;
			event->type = NP_EVENT_FAILED;
			event->error = NP_ERROR_NO_SERVER;
			return 1;
		}
		if (now - net->asked >= ASK_INTERVAL)
		{
			net->asked = now;
			online_send_enter(net);
		}
		return 0;
	}

	if (now - net->kept >= KEEP_INTERVAL)
		online_send_keep(net, now);
	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		if (net->peers[index].used && !net->peers[index].dead)
			online_tend_peer(net, &net->peers[index], now);
	}
	if (!net->server_lost && now - net->stated > SERVER_TIMEOUT)
	{
		net->server_lost = 1;
		event->type = NP_EVENT_FAILED;
		event->error = NP_ERROR_GONE;
		return 1;
	}
	/* what the receive loop left ready to hand out */
	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];
		const np_message *message = &peer->incoming[peer->receive_next % NP_WINDOW];

		if (peer->left_due || (peer->used && peer->joined && message->used && message->sequence == peer->receive_next))
			return online_np_poll(net, event);
	}
	return 0;
}

int online_np_send(netplay *net, int slot, int reliable, const void *data, int size)
{
	np_peer *peer = net->state == IN_ROOM ? online_find_peer(net, slot) : NULL;

	if (!peer || !peer->joined || size < 0 || size > NP_MAX_MESSAGE)
		return 0;
	if (reliable)
	{
		np_message *message = &peer->outgoing[peer->send_next % NP_WINDOW];

		if ((uint16_t)(peer->send_next - peer->remote_next) >= NP_WINDOW || message->used)
			return 0;
		message->used = 1;
		message->tries = 0;
		message->sequence = peer->send_next++;
		message->size = (uint16_t)size;
		memcpy(message->data, data, (size_t)size);
		online_send_message(net, peer, message, online_now_of(net));
		return 1;
	}
	memcpy(net->plain + INNER_HEADER, data, (size_t)size);
	online_send_sealed(net, peer, UNRELIABLE, size, online_path_of(peer));
	return 1;
}

void online_np_leave(netplay *net)
{
	int index, times;

	if (net->state == IN_ROOM)
	{
		/* (three times, as nothing answers it; lost all the same, the
		others notice the silence) */
		for (times = 0; times < 3; times++)
		{
			for (index = 0; index < NP_MAX_PEERS; index++)
			{
				if (net->peers[index].used && !net->peers[index].dead)
					online_send_sealed(net, &net->peers[index], BYE, 0, online_path_of(&net->peers[index]));
			}
		}
		memcpy(online_begin(net, LEAVE, LEAVE_SIZE) + 4, net->token, 16);
		online_transmit(net, &net->config.server, LEAVE_SIZE);
	}
	online_crypto_wipe(net, sizeof(*net));
}

int online_np_slot(const netplay *net)
{
	return net->slot;
}

int online_np_is_direct(const netplay *net, int slot)
{
	const np_peer *peer = online_find_peer((netplay *)net, slot);

	return peer && peer->direct;
}

uint32_t online_np_rtt(const netplay *net, int slot)
{
	const np_peer *peer = online_find_peer((netplay *)net, slot);

	return peer ? peer->rtt : 0;
}

/* ---------- client/lockstep.c */

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LOCKSTEP.C: see lockstep.h.

One unreliable message, sent every frame: all the input the other console has
not said it has, so that a lost packet costs nothing but the time to the next.

  0xFF, round 4, next input wanted 4, checksum's update plus one 4 (0: none),
  checksum 4, first input's update 4, inputs 1, bytes in each 1, the inputs */


enum
{
	LOCKSTEP_MARK = 0xFF,
	LOCKSTEP_HEADER = 23,
	LOCKSTEP_MASK = NP_LOCKSTEP_RING - 1
};

typedef char lockstep_ring_is_large_enough[NP_LOCKSTEP_RING > 2 * NP_LOCKSTEP_DELAY + 2 &&
	(NP_LOCKSTEP_RING & (NP_LOCKSTEP_RING - 1)) == 0 ? 1 : -1];
typedef char lockstep_message_fits[LOCKSTEP_HEADER + (NP_LOCKSTEP_DELAY + 1) * 2 * NP_LOCKSTEP_INPUT <= NP_MAX_MESSAGE ? 1 : -1];

void online_lockstep_put(uint8_t *to, uint32_t value)
{
	to[0] = (uint8_t)value;
	to[1] = (uint8_t)(value >> 8);
	to[2] = (uint8_t)(value >> 16);
	to[3] = (uint8_t)(value >> 24);
}

uint32_t online_lockstep_get(const uint8_t *from)
{
	return (uint32_t)from[0] | (uint32_t)from[1] << 8 | (uint32_t)from[2] << 16 | (uint32_t)from[3] << 24;
}

int online_np_lockstep_delay(uint32_t rtt, int milliseconds_per_update)
{
	/* one way, a little over for unevenness, and the frame it waits to be sent */
	int delay = (int)(rtt / 2 + 10) / milliseconds_per_update + 2;

	return delay > NP_LOCKSTEP_DELAY ? NP_LOCKSTEP_DELAY : delay;
}

int online_np_lockstep_start(np_lockstep *lock, netplay *net, int peer, int input_size, int delay, uint32_t round)
{
	if (input_size < 1 || input_size > NP_LOCKSTEP_INPUT || delay < 1 || delay > NP_LOCKSTEP_DELAY)
		return 0;
	memset(lock, 0, sizeof(*lock));
	lock->net = net;
	lock->peer = peer;
	lock->size = input_size;
	lock->delay = delay;
	lock->round = round;
	lock->given = (uint32_t)delay;
	return 1;
}

void online_lockstep_compare(np_lockstep *lock, uint32_t tick)
{
	uint32_t at = tick & LOCKSTEP_MASK;

	if (tick >= lock->checked || lock->checked - tick > NP_LOCKSTEP_RING || lock->their_sum_ticks[at] != tick + 1)
		return;
	if (lock->our_sums[at] != lock->their_sums[at] && (!lock->desynced || tick < lock->desync_tick))
	{
		lock->desynced = 1;
		lock->desync_tick = tick;
	}
}

int online_np_lockstep_receive(np_lockstep *lock, const np_event *event)
{
	const uint8_t *data = event->data;
	uint32_t first, wanted, sum_tick, tick;
	int count, index;

	if (event->type != NP_EVENT_MESSAGE || event->reliable || event->size < 1 || data[0] != LOCKSTEP_MARK)
		return 0;
	if (event->size < LOCKSTEP_HEADER || event->peer != lock->peer || online_lockstep_get(data + 1) != lock->round ||
		data[22] != lock->size || event->size != LOCKSTEP_HEADER + data[21] * data[22])
		return 1;

	wanted = online_lockstep_get(data + 5);
	if (wanted > lock->taken && wanted <= lock->given)
		lock->taken = wanted;

	first = online_lockstep_get(data + 17);
	count = data[21];
	for (index = 0; index < count; index++)
	{
		tick = first + (uint32_t)index;
		/* only the next one, and never one that would write over input not
		used yet: a console that keeps the rules is not that far ahead */
		if (tick != lock->heard || tick - lock->tick >= NP_LOCKSTEP_RING)
			continue;
		memcpy(lock->theirs[tick & LOCKSTEP_MASK], data + LOCKSTEP_HEADER + index * lock->size, (size_t)lock->size);
		lock->heard++;
	}

	sum_tick = online_lockstep_get(data + 9);
	if (sum_tick)
	{
		lock->their_sums[(sum_tick - 1) & LOCKSTEP_MASK] = online_lockstep_get(data + 13);
		lock->their_sum_ticks[(sum_tick - 1) & LOCKSTEP_MASK] = sum_tick;
		online_lockstep_compare(lock, sum_tick - 1);
	}
	return 1;
}

void online_np_lockstep_input(np_lockstep *lock, const void *input)
{
	if (lock->given > lock->tick + (uint32_t)lock->delay)
		return;
	memcpy(lock->ours[lock->given & LOCKSTEP_MASK], input, (size_t)lock->size);
	lock->given++;
}

int online_np_lockstep_step(np_lockstep *lock, uint8_t inputs[2][NP_LOCKSTEP_INPUT])
{
	uint32_t at = lock->tick & LOCKSTEP_MASK;
	int us = online_np_slot(lock->net) < lock->peer ? 0 : 1;

	if (lock->tick >= lock->given || lock->tick >= lock->heard)
		return 0;
	memset(inputs, 0, 2 * NP_LOCKSTEP_INPUT);
	memcpy(inputs[us], lock->ours[at], (size_t)lock->size);
	memcpy(inputs[1 - us], lock->theirs[at], (size_t)lock->size);
	lock->tick++;
	return 1;
}

void online_np_lockstep_check(np_lockstep *lock, uint32_t checksum)
{
	uint32_t tick = lock->tick - 1;

	if (!lock->tick)
		return;
	lock->our_sums[tick & LOCKSTEP_MASK] = checksum;
	lock->checked = lock->tick;
	online_lockstep_compare(lock, tick);
}

void online_np_lockstep_send(np_lockstep *lock)
{
	uint8_t message[LOCKSTEP_HEADER + (NP_LOCKSTEP_DELAY + 1) * 2 * NP_LOCKSTEP_INPUT];
	uint32_t count = lock->given - lock->taken, index;

	message[0] = LOCKSTEP_MARK;
	online_lockstep_put(message + 1, lock->round);
	online_lockstep_put(message + 5, lock->heard);
	online_lockstep_put(message + 9, lock->checked);
	online_lockstep_put(message + 13, lock->checked ? lock->our_sums[(lock->checked - 1) & LOCKSTEP_MASK] : 0);
	online_lockstep_put(message + 17, lock->taken);
	if (count > (NP_LOCKSTEP_DELAY + 1) * 2)
		count = (NP_LOCKSTEP_DELAY + 1) * 2;
	message[21] = (uint8_t)count;
	message[22] = (uint8_t)lock->size;
	for (index = 0; index < count; index++)
	{
		memcpy(message + LOCKSTEP_HEADER + index * (uint32_t)lock->size,
			lock->ours[(lock->taken + index) & LOCKSTEP_MASK], (size_t)lock->size);
	}
	online_np_send(lock->net, lock->peer, 0, message, LOCKSTEP_HEADER + (int)count * lock->size);
}

/* ---------- client/link.c */

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LINK.C: see link.h and ../LINKING.md */


/* no I, O, 0 or 1 */
static const char online_letters[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static const char online_digits[] = "0123456789abcdef";

void online_add(crypto_blake2b_ctx *hash, const char *text)
{
	online_crypto_blake2b_update(hash, (const uint8_t *)text, strlen(text));
}

void online_to_hex(char *to, const uint8_t *from, int size)
{
	int i;

	for (i = 0; i < size; i++)
	{
		to[i * 2] = online_digits[from[i] >> 4];
		to[i * 2 + 1] = online_digits[from[i] & 15];
	}
	to[size * 2] = 0;
}

int online_all_letters(const char *text, int count)
{
	int i;

	for (i = 0; i < count; i++)
		if (!text[i] || !strchr(online_letters, text[i]))
			return 0;
	return 1;
}

/* strcspn and strspn, which a game may not have */
int online_link_line(const char *text)
{
	int n = 0;

	while (text[n] && text[n] != '\r' && text[n] != '\n')
		n++;
	return n;
}

/* the length of the line without its seal, or 0: not from the store */
int online_sealed(const link_try *link, const char *text)
{
	crypto_blake2b_ctx hash;
	uint8_t seal[64];
	char hex[65];
	int length = online_link_line(text), i, wrong = 0;

	if (length < 66 || length > 400 || text[length - 65] != '\t')
		return 0;
	online_crypto_blake2b_init(&hash, 64);
	online_add(&hash, "xbhs seal\n");
	online_crypto_blake2b_update(&hash, link->seal, 32);
	online_crypto_blake2b_update(&hash, (const uint8_t *)text, (size_t)(length - 65));
	online_crypto_blake2b_final(&hash, seal);
	online_to_hex(hex, seal, 32);
	for (i = 0; i < 64; i++)
		wrong |= hex[i] ^ text[length - 64 + i];
	return wrong ? 0 : length - 65;
}

/* 50 of these, the one used last first: the title id of the game it was typed
in, then 32 UTF-16 letters. Unused ones are zeros */
int online_link_name(const uint8_t *file, int file_size, char *name, int size)
{
	int i, at = 0, spaces = 1;
	unsigned c;

	name[0] = 0;
	if (file_size != LINK_NAMES_SIZE)
		return 0;
	for (i = 4; i < 68 && at < size - 3; i += 2)
	{
		c = file[i] | (unsigned)file[i + 1] << 8;
		if (!c)
			break;
		if (c < ' ' || (c >= 0x7F && c < 0xA0) || c >= 0xD800)
			continue;	/* not a letter, or half of one */
		spaces &= c == ' ';
		if (c < 0x80)
			name[at++] = (char)c;
		else if (c < 0x800)
		{
			name[at++] = (char)(0xC0 | c >> 6);
			name[at++] = (char)(0x80 | (c & 63));
		}
		else
		{
			name[at++] = (char)(0xE0 | c >> 12);
			name[at++] = (char)(0x80 | (c >> 6 & 63));
			name[at++] = (char)(0x80 | (c & 63));
		}
	}
	name[spaces ? 0 : at] = 0;
	return !spaces;
}

void online_link_ask(link_try *link, uint8_t *random, const uint8_t *store, const char *name, char *text, int size)
{
	crypto_blake2b_ctx hash;
	uint8_t shared[32], mine[32], both[64];
	int i, at;

	memset(link, 0, sizeof(*link));
	memcpy(link->secret, random, 32);
	online_crypto_wipe(random, 32);
	online_crypto_x25519_public_key(mine, link->secret);
	online_crypto_x25519(shared, link->secret, store);
	online_crypto_wipe(link->secret, 32);
	online_crypto_blake2b_init(&hash, 64);
	online_add(&hash, "xbhs link\n");
	online_crypto_blake2b_update(&hash, shared, 32);
	online_crypto_blake2b_update(&hash, mine, 32);
	online_crypto_blake2b_update(&hash, store, 32);
	online_crypto_blake2b_final(&hash, both);
	for (i = 0; i < 16; i++)
		link->account_secret[i] = online_letters[both[i] & 31];
	memcpy(link->seal, both + 32, 32);
	online_crypto_wipe(shared, 32);
	online_crypto_wipe(both, 64);

	text[0] = 0;
	if (size < 68)
		return;
	online_to_hex(text, mine, 32);
	at = 64;
	text[at++] = '\t';
	for (i = 0; name[i] && i < 96 && at < size - 1; i++)
		text[at++] = (unsigned char)name[i] < ' ' ? ' ' : name[i];
	/* never half a letter */
	if (name[i] && (name[i] & 0xC0) == 0x80)
	{
		while (at > 65 && (text[at - 1] & 0xC0) == 0x80)
			at--;
		if (at > 65)
			at--;
	}
	text[at] = 0;
}

int online_link_answer(link_try *link, const char *text)
{
	/* code <TAB> ABCDEF <TAB> 32 hex digits */
	if (online_sealed(link, text) != 5 + 7 + 32 || memcmp(text, "code\t", 5) || !online_all_letters(text + 5, 6) || text[11] != '\t')
		return 0;
	memcpy(link->code, text + 5, 6);
	link->code[6] = 0;
	memcpy(link->ticket, text + 12, 32);
	link->ticket[32] = 0;
	return 1;
}

int online_link_poll(link_try *link, const char *text, link_account *account)
{
	int length, user;

	if (!strncmp(text, "waiting", 7))
		return LINK_WAITING;
	/* linked <TAB> ABCD <TAB> user */
	length = online_sealed(link, text);
	user = length - 12;
	if (user < 1 || user >= (int)sizeof(account->user) || memcmp(text, "linked\t", 7) || !online_all_letters(text + 7, 4) || text[11] != '\t')
		return LINK_BAD;
	memset(account, 0, sizeof(*account));
	memcpy(account->id, text + 7, 4);
	memcpy(account->secret, link->account_secret, 16);
	memcpy(account->user, text + 12, (size_t)user);
	online_crypto_wipe(link, sizeof(*link));
	return LINK_DONE;
}

int online_link_write(const link_account *account, char *text, int size)
{
	if (size < (int)(5 + 4 + 16 + 7 + strlen(account->user) + 3))
		return 0;
	strcpy(text, "key=");
	strcat(text, account->id);
	strcat(text, account->secret);
	strcat(text, "\r\nuser=");
	strcat(text, account->user);
	strcat(text, "\r\n");
	return (int)strlen(text);
}

int online_link_typed(link_account *account, const char *key)
{
	char all[21];
	int count = 0;

	for (; *key && *key != '\r' && *key != '\n'; key++)
	{
		char c = *key >= 'a' && *key <= 'z' ? (char)(*key - 32) : *key;

		if (c == '-' || c == ' ')
			continue;
		if (count == 20 || !strchr(online_letters, c))
			return 0;
		all[count++] = c;
	}
	if (count != 20)
		return 0;
	memset(account, 0, sizeof(*account));
	memcpy(account->id, all, 4);
	memcpy(account->secret, all + 4, 16);
	return 1;
}

int online_link_read(link_account *account, const char *text)
{
	link_account found;
	const char *line, *user = 0;
	int have = 0;

	memset(&found, 0, sizeof(found));
	for (line = text; *line;)
	{
		if (!strncmp(line, "key=", 4))
			have = online_link_typed(&found, line + 4);
		else if (!strncmp(line, "user=", 5))
			user = line + 5;
		line += online_link_line(line);
		while (*line == '\r' || *line == '\n')
			line++;
	}
	if (!have)
		return 0;
	if (user)
	{
		size_t length = (size_t)online_link_line(user);

		if (length >= sizeof(found.user))
			length = sizeof(found.user) - 1;
		memcpy(found.user, user, length);
	}
	*account = found;
	return 1;
}

void online_link_sign(const link_account *account, const char *what, const char *hash, char signature[65])
{
	crypto_blake2b_ctx sum;
	uint8_t out[64];

	online_crypto_blake2b_init(&sum, 64);
	online_add(&sum, what);
	online_add(&sum, "\n");
	online_add(&sum, account->secret);
	online_add(&sum, "\n");
	online_add(&sum, hash);
	online_crypto_blake2b_final(&sum, out);
	online_to_hex(signature, out, 32);
}

const char *online_link_error(const char *text)
{
	const char *word;

	if (strncmp(text, "error\t", 6))
		return 0;
	word = strchr(text + 6, '\t');
	return word ? word + 1 : text + 6;
}

/* ---------- client/social.c */

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

SOCIAL.C: see social.h and docs/SOCIAL.md of the store */


#define SOCIAL_BOX (24 + 16 + SOCIAL_CODE)
#define SOCIAL_FACE_TEXT 2732          /* a picture in base64 */

enum { SOCIAL_FACE_NONE, SOCIAL_FACE_WANTED, SOCIAL_FACE_MISSING, SOCIAL_FACE_HERE = 0x46414345 };

static const char online_social_digits[] = "0123456789abcdef";

void online_social_hex(char *to, const uint8_t *from, int size)
{
	int i;

	for (i = 0; i < size; i++)
	{
		to[i * 2] = online_social_digits[from[i] >> 4];
		to[i * 2 + 1] = online_social_digits[from[i] & 15];
	}
	to[size * 2] = 0;
}

int online_social_unhex(uint8_t *to, const char *from, int size)
{
	int i, value = 0;

	for (i = 0; i < size * 2; i++)
	{
		const char *at = from[i] ? strchr(online_social_digits, from[i]) : 0;

		if (!at)
			return 0;
		value = (value << 4 | (int)(at - online_social_digits)) & 255;
		if (i & 1)
			to[i / 2] = (uint8_t)value;
	}
	return from[size * 2] == 0;
}

/* ---------- writing: at is kept below size - 1, and what does not fit is left out */

int online_social_put(char *text, int at, int size, const char *what)
{
	while (*what && at < size - 1)
		text[at++] = *what++;
	text[at] = 0;
	return at;
}

/* no tab or line may get into a field */
int online_social_put_field(char *text, int at, int size, const char *what)
{
	int from = at;

	at = online_social_put(text, at, size, what);
	for (; from < at; from++)
		if ((unsigned char)text[from] < ' ')
			text[from] = ' ';
	return at;
}

int online_social_put_number(char *text, int at, int size, uint32_t value)
{
	char online_digits[11];
	int i = 10;

	online_digits[10] = 0;
	do
	{
		online_digits[--i] = (char)('0' + value % 10);
		value /= 10;
	} while (value);
	return online_social_put(text, at, size, online_digits + i);
}

void online_social_hash(uint8_t out[32], const char *what, const uint8_t *key, int key_size, const char *text, int size)
{
	crypto_blake2b_ctx hash;
	uint8_t all[64];

	online_crypto_blake2b_init(&hash, 64);
	online_crypto_blake2b_update(&hash, (const uint8_t *)what, strlen(what));
	online_crypto_blake2b_update(&hash, key, (size_t)key_size);
	online_crypto_blake2b_update(&hash, (const uint8_t *)text, (size_t)size);
	online_crypto_blake2b_final(&hash, all);
	memcpy(out, all, 32);
	online_crypto_wipe(all, 64);
}

/* ---------- reading */

/* takes the next field out of a line, and the line's end: the text is cut up */
char *online_social_field(char **line)
{
	char *field = *line, *at = field;

	while (*at && *at != '\t')
		at++;
	if (*at)
		*at++ = 0;
	*line = at;
	return field;
}

/* as much as fits, and no half of a letter in UTF-8 */
void online_social_copy(char *to, int size, const char *from)
{
	int length = (int)strlen(from);

	if (length >= size)
	{
		length = size - 1;
		while (length > 0 && ((unsigned char)from[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(to, from, (size_t)length);
	to[length] = 0;
}

int online_social_number(const char *text)
{
	int value = 0, i;

	for (i = 0; i < 9 && text[i] >= '0' && text[i] <= '9'; i++)
		value = value * 10 + text[i] - '0';
	return value;
}

void online_social_tell(social_client *social, int type, const char *name, const char *text, const char *note, int number, int was)
{
	social_event *event;

	if (social->event_count == SOCIAL_EVENTS)      /* the oldest is lost */
	{
		social->event_first = (social->event_first + 1) % SOCIAL_EVENTS;
		social->event_count--;
	}
	event = &social->events[(social->event_first + social->event_count++) % SOCIAL_EVENTS];
	event->type = type;
	online_social_copy(event->name, sizeof(event->name), name);
	online_social_copy(event->text, sizeof(event->text), text);
	online_social_copy(event->note, sizeof(event->note), note);
	event->number = number;
	event->was = was;
}

int online_social_queue(social_client *social, const char *line, int size)
{
	if (social->queued + size >= SOCIAL_QUEUE)
		return 0;
	memcpy(social->queue + social->queued, line, (size_t)size);
	social->queued += size;
	social->quick = 1;
	return 1;
}

/* ---------- invites: only the friend's console can read the code */

void online_social_box_key(uint8_t key[32], social_client *social, const uint8_t other[32], int ours)
{
	uint8_t shared[32], both[64];

	online_crypto_x25519(shared, social->secret, other);
	memcpy(both, ours ? social->pub : other, 32);
	memcpy(both + 32, ours ? other : social->pub, 32);
	online_social_hash(key, "xbhs call\n", shared, 32, (const char *)both, 64);
	online_crypto_wipe(shared, 32);
}

int online_social_invite_friend(social_client *social, const social_friend *who, const char *code)
{
	uint8_t box[SOCIAL_BOX], key[32];
	char plain[SOCIAL_CODE], line[16 + SOCIAL_NAME + 64 + SOCIAL_BOX * 2 + 4];
	int at;

	if (strlen(code) >= SOCIAL_CODE || !social->config.random(social->config.user, box, 24))
		return 0;
	memset(plain, 0, sizeof(plain));
	memcpy(plain, code, strlen(code));
	online_social_box_key(key, social, who->key, 1);
	online_crypto_aead_lock(box + 40, box + 24, key, box, 0, 0, (const uint8_t *)plain, SOCIAL_CODE);
	online_crypto_wipe(key, 32);
	at = online_social_put(line, 0, sizeof(line), "call\t");
	at = online_social_put_field(line, at, sizeof(line), who->name);
	at = online_social_put(line, at, sizeof(line), "\t");
	online_social_hex(line + at, who->key, 32);
	at = online_social_put(line, at + 64, sizeof(line), "\t");
	online_social_hex(line + at, box, SOCIAL_BOX);
	at = online_social_put(line, at + SOCIAL_BOX * 2, sizeof(line), "\n");
	return online_social_queue(social, line, at);
}

void online_social_heard(social_client *social, uint32_t now, char *line)
{
	const char *id = online_social_field(&line), *from = online_social_field(&line);
	char text[24];
	uint8_t other[32], box[SOCIAL_BOX], key[32];
	social_invite *call;
	int i, at;

	online_social_field(&line);     /* the game: always this one */
	if (strlen(id) != 8)
		return;
	for (i = 0; i < 8; i++)
		if (!strcmp(social->heard[i], id))
			return;
	at = online_social_put(text, 0, sizeof(text), "heard\t");
	at = online_social_put_field(text, at, sizeof(text), id);
	at = online_social_put(text, at, sizeof(text), "\n");
	if (social->queued + at >= SOCIAL_QUEUE)
		return;              /* it comes again */
	memcpy(social->queue + social->queued, text, (size_t)at);
	social->queued += at;
	strcpy(social->heard[social->heard_at], id);
	social->heard_at = (social->heard_at + 1) % 8;

	if (!online_social_unhex(other, online_social_field(&line), 32) || !online_social_unhex(box, online_social_field(&line), SOCIAL_BOX))
		return;
	if (social->invites == SOCIAL_CALLS)
	{
		memmove(social->calls, social->calls + 1, sizeof(social->calls[0]) * (SOCIAL_CALLS - 1));
		social->invites--;
	}
	call = &social->calls[social->invites];
	online_social_box_key(key, social, other, 0);
	i = online_crypto_aead_unlock((uint8_t *)call->code, box + 24, key, box, 0, 0, box + 40, SOCIAL_CODE);
	online_crypto_wipe(key, 32);
	if (i || call->code[SOCIAL_CODE - 1])
		return;
	strcpy(call->id, id);
	online_social_copy(call->from, SOCIAL_NAME, from);
	call->at = now;
	social->invites++;
	online_social_tell(social, SOCIAL_EVENT_CALL, from, "", "", 0, 0);
}

void online_social_invite_done(social_client *social, const char *id)
{
	int i;

	for (i = 0; i < social->invites; i++)
		if (!strcmp(social->calls[i].id, id))
		{
			memmove(&social->calls[i], &social->calls[i + 1], sizeof(social->calls[0]) * (size_t)(social->invites - i - 1));
			social->invites--;
			return;
		}
}

/* ---------- what people wear */

void online_social_faces(social_client *social, social_face *faces, int count)
{
	int i;

	social->faces = faces;
	social->face_count = count;
	social->quick = 1;
	for (i = 0; i < count; i++)
	{
		if (faces[i].state != SOCIAL_FACE_HERE)
			faces[i].state = SOCIAL_FACE_NONE;
		faces[i].used = faces[i].due = 0;
	}
}

const social_look *online_social_look_of(const social_client *social, const char *name)
{
	int i;

	for (i = 0; i < social->looked; i++)
		if (!strcmp(social->looks[i].name, name))
			return &social->looks[i];
	return 0;
}

void online_social_wears(social_client *social, char *line)
{
	const char *name = online_social_field(&line), *face = online_social_field(&line), *color = online_social_field(&line), *title = online_social_field(&line);
	social_look look;
	uint8_t rgb[3];
	int i, k;

	memset(&look, 0, sizeof(look));
	online_social_copy(look.name, SOCIAL_NAME, name);
	online_social_copy(look.title, sizeof(look.title), title);
	look.pictured = online_social_unhex(look.face, face, 8);
	if (online_social_unhex(rgb, color, 3))
		look.color = 0xFF000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
	for (i = 0; i < social->looked && strcmp(social->looks[i].name, look.name); i++)
		;
	if (!look.pictured && !look.color && !look.title[0])
	{
		if (i < social->looked)
			social->looks[i] = social->looks[--social->looked];
		return;
	}
	if (i == SOCIAL_LOOKS)           /* somebody in here is no friend any more */
	{
		for (i = 0; i < SOCIAL_LOOKS; i++)
		{
			for (k = 0; k < social->count && strcmp(social->friends[k].name, social->looks[i].name); k++)
				;
			if (k == social->count && strcmp(social->looks[i].name, social->user))
				break;
		}
		if (i == SOCIAL_LOOKS)
			return;
	}
	else if (i == social->looked)
		social->looked++;
	social->looks[i] = look;
}

const uint8_t *online_social_face_of(social_client *social, const social_look *look, uint32_t now)
{
	social_face *face, *oldest = 0;
	int i;

	if (!look || !look->pictured)
		return 0;
	for (i = 0; i < social->face_count; i++)
	{
		face = &social->faces[i];
		if (face->state != SOCIAL_FACE_NONE && !memcmp(face->id, look->face, 8))
		{
			face->used = now;
			return face->state == SOCIAL_FACE_HERE ? face->data : 0;
		}
		if (social->waiting == 2 && i == social->face_asked)
			continue;
		if (!oldest || (oldest->state != SOCIAL_FACE_NONE && (face->state == SOCIAL_FACE_NONE || now - face->used > now - oldest->used)))
			oldest = face;
	}
	/* (one that is being drawn too stays: with too little room some have none, and nothing is fetched over and over) */
	if (!oldest || (oldest->state != SOCIAL_FACE_NONE && now - oldest->used < 5000))
		return 0;
	oldest->state = SOCIAL_FACE_WANTED;
	oldest->used = oldest->due = now;
	memcpy(oldest->id, look->face, 8);
	return 0;
}

int online_social_face_request(social_client *social, uint32_t now, char *text, int size, const char **path)
{
	int i;

	for (i = 0; i < social->face_count && size > 16; i++)
		if (social->faces[i].state == SOCIAL_FACE_WANTED && (int32_t)(now - social->faces[i].due) >= 0 && now - social->faces[i].used < 20000)
		{
			social->face_asked = i;
			social->waiting = 2;
			online_social_hex(text, social->faces[i].id, 8);
			*path = "/api/social/v1/face";
			return 16;
		}
	return 0;
}

int online_social_digit(char c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
}

/* anybody on the way may have changed it: only what has the right id is a picture */
void online_social_face_answer(social_client *social, uint32_t now, int status, const char *text)
{
	social_face *face = &social->faces[social->face_asked];
	uint8_t all[64];
	int i, k, value, at = 0;

	if (status == 404)
	{
		face->state = SOCIAL_FACE_MISSING;
		return;
	}
	face->due = now + 30000;
	if (status != 200 || strlen(text) != SOCIAL_FACE_TEXT || text[SOCIAL_FACE_TEXT - 1] != '=')
		return;
	for (i = 0; i < SOCIAL_FACE_TEXT; i += 4)
	{
		for (value = k = 0; k < 4; k++)
		{
			int digit = i + k == SOCIAL_FACE_TEXT - 1 ? 0 : online_social_digit(text[i + k]);

			if (digit < 0)
				return;
			value = value << 6 | digit;
		}
		for (k = 16; k >= 0 && at < SOCIAL_FACE_BYTES; k -= 8)
			face->data[at++] = (uint8_t)(value >> k);
	}
	online_crypto_blake2b(all, 64, face->data, SOCIAL_FACE_BYTES);
	if (!memcmp(all, face->id, 8))
		face->state = SOCIAL_FACE_HERE;
}

/* one pixel, times 3 so that nothing is lost */
void online_social_face_pixel(const uint8_t *data, int x, int y, int rgb[3])
{
	const uint8_t *block = data + (y / 4 * (SOCIAL_FACE / 4) + x / 4) * 8;
	int one = block[0] | block[1] << 8, two = block[2] | block[3] << 8, pick = block[4 + y % 4] >> x % 4 * 2 & 3;
	int first = pick == 0 ? 3 : pick == 1 ? 0 : pick == 2 ? 2 : 1;

	rgb[0] += ((one >> 11) * first + (two >> 11) * (3 - first)) * 255 / 31;
	rgb[1] += ((one >> 5 & 63) * first + (two >> 5 & 63) * (3 - first)) * 255 / 63;
	rgb[2] += ((one & 31) * first + (two & 31) * (3 - first)) * 255 / 31;
}

void online_social_face_draw(const uint8_t *data, uint32_t *to, int pitch, int size)
{
	int x, y, i, j;

	for (y = 0; y < size; y++)
		for (x = 0; x < size; x++)
		{
			int left = x * SOCIAL_FACE / size, right = (x + 1) * SOCIAL_FACE / size, top = y * SOCIAL_FACE / size, low = (y + 1) * SOCIAL_FACE / size;
			int rgb[3] = { 0, 0, 0 }, count = (right - left) * (low - top) * 3;

			for (j = top; j < low; j++)
				for (i = left; i < right; i++)
					online_social_face_pixel(data, i, j, rgb);
			to[y * pitch + x] = 0xFF000000u | (uint32_t)(rgb[0] / count) << 16 | (uint32_t)(rgb[1] / count) << 8 | (uint32_t)(rgb[2] / count);
		}
}

/* ---------- the talk with the store */

int online_social_start(social_client *social, const social_config *config, const link_account *account, uint32_t now)
{
	memset(social, 0, sizeof(*social));
	social->config = *config;
	if (!account->id[0])
	{
		social->state = SOCIAL_NOT_LINKED;
		return 0;
	}
	if (!config->random(config->user, social->secret, 32))
		return 0;
	online_crypto_x25519_public_key(social->pub, social->secret);
	social->account = *account;
	online_social_copy(social->user, sizeof(social->user), account->user);
	social->state = SOCIAL_CONNECTING;
	social->due = now;
	return 1;
}

int online_social_seal(char *text, int at, int size, const char *what, const uint8_t *key, int key_size, int length)
{
	uint8_t seal[32];

	if (at + 72 > size)
		return 0;
	online_social_hash(seal, what, key, key_size, text, length);
	at = online_social_put(text, at, size, "seal\t");
	online_social_hex(text + at, seal, 32);
	return online_social_put(text, at + 64, size, "\n");
}

int online_social_request(social_client *social, uint32_t now, char *text, int size, const char **path)
{
	int at = 0;
	uint8_t random[16], key[17];

	if ((social->state != SOCIAL_CONNECTING && social->state != SOCIAL_ON) || social->waiting)
		return 0;
	if ((int32_t)(now - social->due) < 0 && !(social->quick && !social->failures && now - social->last >= 1000))
		return social->state == SOCIAL_ON && !social->failures ? online_social_face_request(social, now, text, size, path) : 0;
	if (social->state == SOCIAL_CONNECTING)
	{
		if (!social->config.random(social->config.user, random, 16))
			return 0;
		online_social_hex(social->nonce, random, 16);
		at = online_social_put(text, at, size, "hello\t");
		at = online_social_put(text, at, size, social->account.id);
		at = online_social_put(text, at, size, "\t");
		at = online_social_put(text, at, size, social->nonce);
		at = online_social_put(text, at, size, "\t");
		if (at + 200 > size)
			return 0;
		online_social_hex(text + at, social->pub, 32);
		at = online_social_put(text, at + 64, size, "\t");
		at = online_social_put(text, at, size, social->config.game);
		at = online_social_put(text, at, size, "\t");
		at = online_social_put_field(text, at, size, social->config.version);
		memcpy(key, social->account.secret, 16);
		key[16] = '\n';
		text[at] = '\n';
		at = online_social_seal(text, at + 1, size, "xbhs hello\n", key, 17, at);
		*path = "/api/social/v1/hello";
	}
	else
	{
		/* the same number again gets the same answer: so it has to say the same */
		if (!social->sent)
		{
			social->number++;
			social->sent = social->queued ? social->queued : -1;
		}
		social->quick = 0;
		at = online_social_put(text, at, size, social->id);
		at = online_social_put(text, at, size, "\t");
		at = online_social_put_number(text, at, size, social->number);
		at = online_social_put(text, at, size, social->said == SOCIAL_PLAYING ? "\nat\tplaying\t" : social->said == SOCIAL_LOBBY ? "\nat\tlobby\t" : "\nat\tmenu\t");
		at = online_social_put_field(text, at, size, social->text);
		at = online_social_put(text, at, size, social->open ? "\t1\n" : "\t0\n");
		if (social->mail)
			at = online_social_put(text, at, size, "mail\n");
		if (social->faces)
			at = online_social_put(text, at, size, "looks\n");
		if (social->sent > 0)
		{
			if (at + social->sent + 80 > size)
				return 0;
			memcpy(text + at, social->queue, (size_t)social->sent);
			at += social->sent;
		}
		text[at] = 0;
		at = online_social_seal(text, at, size, "xbhs up\n", social->session, 32, at);
		*path = "/api/social/v1/turn";
	}
	social->waiting = at ? 1 : 0;
	return at;
}

/* the length without the seal's line, or 0 */
int online_social_opened(const uint8_t *key, const char *text)
{
	uint8_t seal[32], theirs[32];
	char hex[65];
	int length = (int)strlen(text), i, wrong = 0;

	if (length < 72 || length >= SOCIAL_TEXT || text[length - 1] != '\n')
		return 0;
	length -= 70;
	if (memcmp(text + length, "seal\t", 5) || text[length - 1] != '\n')
		return 0;
	memcpy(hex, text + length + 5, 64);
	hex[64] = 0;
	if (!online_social_unhex(theirs, hex, 32))
		return 0;
	online_social_hash(seal, "xbhs down\n", key, 32, text, length);
	for (i = 0; i < 32; i++)
		wrong |= seal[i] ^ theirs[i];
	return wrong ? 0 : length;
}

void online_social_fail(social_client *social, uint32_t now, uint32_t least)
{
	uint32_t wait = 2000u << (social->failures < 5 ? social->failures : 5);

	social->failures++;
	social->due = now + (wait > least ? wait : least);
}

int online_social_welcome(social_client *social, const char *text)
{
	char id[17], nonce[33];
	uint8_t key[128];
	int at;

	/* session TAB 16 hex TAB 32 hex TAB name */
	if (strncmp(text, "session\t", 8) || strlen(text) < 60 || text[24] != '\t' || text[57] != '\t')
		return 0;
	memcpy(id, text + 8, 16);
	memcpy(nonce, text + 25, 32);
	id[16] = nonce[32] = 0;
	at = online_social_put((char *)key, 0, sizeof(key), social->account.secret);
	at = online_social_put((char *)key, at, sizeof(key), "\n");
	at = online_social_put((char *)key, at, sizeof(key), social->nonce);
	at = online_social_put((char *)key, at, sizeof(key), "\n");
	at = online_social_put((char *)key, at, sizeof(key), nonce);
	online_social_hash(social->session, "xbhs social\n", key, at, "", 0);
	online_crypto_wipe(key, sizeof(key));
	at = online_social_opened(social->session, text);
	if (!at || at - 59 >= (int)sizeof(social->user))
		return 0;
	memcpy(social->user, text + 58, (size_t)(at - 59));
	social->user[at - 59] = 0;
	strcpy(social->id, id);
	social->number = 0;
	social->looked = 0;              /* it says all of them again */
	social->sent = 0;                /* what was on its way goes again: the store knows a match that comes twice */
	return 1;
}

void online_social_noted(social_client *social, char *line)
{
	social_note *note = &social->note[social->notes];
	const char *kind;
	int i;

	if (social->notes == SOCIAL_NOTES)
		return;
	memset(note, 0, sizeof(*note));
	note->id = online_social_number(online_social_field(&line));
	online_social_copy(note->from, SOCIAL_NAME, online_social_field(&line));
	kind = online_social_field(&line);
	if (!strcmp(kind, "voice"))
		note->seconds = online_social_number(line) > 0 ? online_social_number(line) : 1;
	else
		online_social_copy(note->text, SOCIAL_NOTE, online_social_field(&line));
	/* read here, and the store had not heard of it yet */
	for (i = 0; i < 4; i++)
		if (note->id <= social->read[i].id && !strcmp(note->from, social->read[i].name))
		{
			if (social->unread > 0)
				social->unread--;
			return;
		}
	social->notes++;
	if (note->id > social->noted)
	{
		social->noted = note->id;
		online_social_tell(social, SOCIAL_EVENT_NOTE, note->from, note->text, "", note->id, note->seconds);
	}
}

void online_social_planned(social_client *social, char *line, const social_plan *old, int olds)
{
	social_plan *plan = &social->plan[social->plans];
	int i;

	if (social->plans == SOCIAL_PLANS)
		return;
	online_social_copy(plan->id, sizeof(plan->id), online_social_field(&line));
	online_social_copy(plan->title, sizeof(plan->title), online_social_field(&line));
	plan->minutes = online_social_number(online_social_field(&line));
	online_social_copy(plan->game, sizeof(plan->game), online_social_field(&line));
	social->plans++;
	for (i = 0; i < olds; i++)
		if (!strcmp(old[i].id, plan->id) && (plan->minutes || !old[i].minutes))
			return;
	online_social_tell(social, SOCIAL_EVENT_PLAN, plan->id, plan->title, plan->game, plan->minutes, 0);
}

void online_social_line(social_client *social, uint32_t now, char *line, char old[][SOCIAL_NAME], int olds, const social_plan *plan, int plans)
{
	const char *word = online_social_field(&line), *a, *b, *c, *online_d;
	int i;

	if (!strcmp(word, "friend"))
	{
		social_friend *f = &social->friends[social->count];

		if (social->count == SOCIAL_FRIENDS)
			return;
		memset(f, 0, sizeof(*f));
		online_social_copy(f->name, SOCIAL_NAME, online_social_field(&line));
		f->online = online_social_number(online_social_field(&line));
		online_social_copy(f->game, sizeof(f->game), online_social_field(&line));
		a = online_social_field(&line);
		f->state = !strcmp(a, "playing") ? SOCIAL_PLAYING : !strcmp(a, "lobby") ? SOCIAL_LOBBY : SOCIAL_MENU;
		online_social_copy(f->text, sizeof(f->text), online_social_field(&line));
		f->open = online_social_number(online_social_field(&line));
		if (f->online && !online_social_unhex(f->key, online_social_field(&line), 32))
			f->online = SOCIAL_AWAY;
		social->count++;
	}
	else if (!strcmp(word, "asks"))
	{
		if (social->asked == SOCIAL_ASKS)
			return;
		a = online_social_field(&line);
		online_social_copy(social->asks[social->asked], SOCIAL_NAME, a);
		for (i = 0; i < olds; i++)
			if (!strcmp(old[i], social->asks[social->asked]))
				break;
		if (i == olds)
			online_social_tell(social, SOCIAL_EVENT_ASKED, a, "", "", 0, 0);
		social->asked++;
	}
	else if (!strcmp(word, "call"))
		online_social_heard(social, now, line);
	else if (!strcmp(word, "more"))
		social->more = online_social_number(line);
	else if (!strcmp(word, "done"))
	{
		a = online_social_field(&line);
		b = online_social_field(&line);
		online_social_tell(social, SOCIAL_EVENT_DONE, b, a, online_social_field(&line), 0, 0);
	}
	else if (!strcmp(word, "error"))
	{
		a = online_social_field(&line);
		online_social_tell(social, SOCIAL_EVENT_ERROR, a, online_social_field(&line), "", 0, 0);
	}
	else if (!strcmp(word, "counted"))
	{
		a = online_social_field(&line);
		if (online_social_number(online_social_field(&line)))
			online_social_tell(social, SOCIAL_EVENT_COUNTED, a, "", "", 0, 0);
	}
	else if (!strcmp(word, "best"))
	{
		a = online_social_field(&line);
		b = online_social_field(&line);
		c = online_social_field(&line);
		online_social_tell(social, SOCIAL_EVENT_BEST, a, "", b, online_social_number(c), online_social_number(online_social_field(&line)));
	}
	else if (!strcmp(word, "won"))
	{
		a = online_social_field(&line);
		b = online_social_field(&line);
		c = online_social_field(&line);
		online_d = online_social_field(&line);
		online_social_tell(social, SOCIAL_EVENT_AWARD, a, b, c, online_social_number(online_d), 0);
	}
	else if (!strcmp(word, "unread"))
		social->unread = online_social_number(line);
	else if (!strcmp(word, "note"))
		online_social_noted(social, line);
	else if (!strcmp(word, "event"))
		online_social_planned(social, line, plan, plans);
	else if (!strcmp(word, "look"))
		online_social_wears(social, line);
	else if (!strcmp(word, "met"))
		online_social_tell(social, SOCIAL_EVENT_MET, online_social_field(&line), "", "", 0, 0);
}

void online_social_lines(social_client *social, uint32_t now, const char *text, int length)
{
	char line[600], old[SOCIAL_ASKS][SOCIAL_NAME];
	social_plan plan[SOCIAL_PLANS];
	int olds = social->asked, plans = social->plans, at = 0, size;

	memcpy(old, social->asks, sizeof(old));
	memcpy(plan, social->plan, sizeof(plan));
	social->count = social->more = social->asked = 0;
	social->unread = social->notes = social->plans = 0;
	while (at < length)
	{
		for (size = 0; text[at + size] != '\n'; size++)
			;
		if (size < (int)sizeof(line))
		{
			memcpy(line, text + at, (size_t)size);
			line[size] = 0;
			online_social_line(social, now, line, old, olds, plan, plans);
		}
		at += size + 1;
	}
}

void online_social_answer(social_client *social, uint32_t now, int status, const char *text)
{
	int length, i;

	if (!social->waiting)
		return;
	if (social->waiting == 2)
	{
		social->waiting = 0;
		online_social_face_answer(social, now, status, text);
		return;
	}
	social->waiting = 0;
	social->last = now;
	for (i = social->invites - 1; i >= 0; i--)
		if (now - social->calls[i].at > 5 * 60000)
			online_social_invite_done(social, social->calls[i].id);
	if (status == 200 && social->state == SOCIAL_CONNECTING && online_social_welcome(social, text))
	{
		social->state = SOCIAL_ON;
		social->failures = 0;
		social->due = now;
		return;
	}
	if (status == 200 && social->state == SOCIAL_ON && (length = online_social_opened(social->session, text)) != 0
		&& !strncmp(text, "ok\t", 3) && (uint32_t)online_social_number(text + 3) == social->number)
	{
		if (social->sent > 0)
		{
			social->queued -= social->sent;
			memmove(social->queue, social->queue + social->sent, (size_t)social->queued);
		}
		social->sent = 0;
		social->failures = 0;
		social->due = now + (social->said == SOCIAL_PLAYING ? 30000 : 15000);
		social->quick = social->queued > 0;
		online_social_lines(social, now, text, length);
		return;
	}
	/* errors are not sealed: they can only make it try again, or later */
	if (!strncmp(text, "error\tsession\t", 14) || !strncmp(text, "error\told\t", 10))
	{
		social->state = SOCIAL_CONNECTING;
		online_social_fail(social, now, 0);
	}
	else if (!strncmp(text, "error\taccount\t", 14) && social->state == SOCIAL_CONNECTING)
		social->state = SOCIAL_NOT_LINKED;
	else if (!strncmp(text, "error\taccount\t", 14))
	{
		social->state = SOCIAL_CONNECTING;
		social->due = now;
	}
	else if (!strncmp(text, "error\tgame\t", 11))
		social->state = SOCIAL_REFUSED;
	else
		online_social_fail(social, now, status ? 30000 : 0);
	if (social->failures > 2)        /* nobody knows any more who is there */
		social->count = social->more = 0;
}

int online_social_next(social_client *social, social_event *event)
{
	if (!social->event_count)
		return 0;
	*event = social->events[social->event_first];
	social->event_first = (social->event_first + 1) % SOCIAL_EVENTS;
	social->event_count--;
	return 1;
}

/* ---------- what the game says */

void online_social_at(social_client *social, int state, const char *text, int open)
{
	char clean[sizeof(social->text)];

	online_social_copy(clean, sizeof(clean), text);
	if (state == social->said && open == social->open && !strcmp(clean, social->text))
		return;
	social->said = state;
	social->open = open;
	strcpy(social->text, clean);
	social->quick = 1;
}

void online_social_soon(social_client *social, uint32_t when)
{
	if (!social->failures && social->state == SOCIAL_ON && (int32_t)(social->due - when) > 0 && when - social->last >= 4000)
		social->due = when;
}

int online_social_friend_word(social_client *social, const char *word, const char *name)
{
	char line[48];
	int at = online_social_put(line, 0, sizeof(line), word);

	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put_field(line, at, sizeof(line), name);
	at = online_social_put(line, at, sizeof(line), "\n");
	if (at >= (int)sizeof(line) - 1)
		return 0;
	return online_social_queue(social, line, at);
}

void online_social_messages(social_client *social)
{
	social->mail = 1;
	social->quick = 1;
}

int online_social_say(social_client *social, const char *name, const char *text)
{
	char line[8 + SOCIAL_NAME + SOCIAL_SAY];
	int at, i;

	for (i = 0; text[i] && (unsigned char)text[i] <= ' '; i++)
		;
	if (!text[i] || strlen(text) > SOCIAL_SAY || strlen(name) >= SOCIAL_NAME)
		return 0;
	at = online_social_put(line, 0, sizeof(line), "say\t");
	at = online_social_put_field(line, at, sizeof(line), name);
	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put_field(line, at, sizeof(line), text);
	at = online_social_put(line, at, sizeof(line), "\n");
	return online_social_queue(social, line, at);
}

int online_social_read(social_client *social, const social_note *note)
{
	char line[8 + SOCIAL_NAME + 12], name[SOCIAL_NAME];
	int id = note->id, at, i, left = 0;

	online_social_copy(name, sizeof(name), note->from);         /* (it may be one of those that move) */
	at = online_social_put(line, 0, sizeof(line), "read\t");
	at = online_social_put_field(line, at, sizeof(line), name);
	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put_number(line, at, sizeof(line), (uint32_t)id);
	at = online_social_put(line, at, sizeof(line), "\n");
	if (!online_social_queue(social, line, at))
		return 0;
	strcpy(social->read[social->read_at].name, name);
	social->read[social->read_at].id = id;
	social->read_at = (social->read_at + 1) % 4;
	for (i = 0; i < social->notes; i++)
	{
		if (social->note[i].id <= id && !strcmp(social->note[i].from, name))
			continue;
		if (left != i)
			social->note[left] = social->note[i];
		left++;
	}
	social->unread -= social->notes - left;
	if (social->unread < left)
		social->unread = left;
	social->notes = left;
	return 1;
}

void online_social_match_id(char id[33], const void *shared, int size)
{
	uint8_t hash[32];

	online_social_hash(hash, "xbhs match\n", (const uint8_t *)shared, size, "", 0);
	online_social_hex(id, hash, 16);
}

int online_social_match(social_client *social, const char *id, const char *mode, const char *map, int won, int seconds, int slot, const char *const *rows, int count)
{
	char line[1024];
	int at, i;

	at = online_social_put(line, 0, sizeof(line), "match\t");
	at = online_social_put(line, at, sizeof(line), id);
	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put(line, at, sizeof(line), mode);
	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put(line, at, sizeof(line), map);
	at = online_social_put(line, at, sizeof(line), won ? "\t1\t" : "\t0\t");
	at = online_social_put_number(line, at, sizeof(line), seconds > 0 ? (uint32_t)seconds : 0);
	at = online_social_put(line, at, sizeof(line), "\t");
	at = online_social_put_number(line, at, sizeof(line), (uint32_t)slot);
	at = online_social_put(line, at, sizeof(line), "\n");
	for (i = 0; i < count; i++)
	{
		if (!rows[i] || !rows[i][0])
			continue;
		at = online_social_put(line, at, sizeof(line), "row\t");
		at = online_social_put_number(line, at, sizeof(line), (uint32_t)i);
		at = online_social_put(line, at, sizeof(line), "\t");
		at = online_social_put_field(line, at, sizeof(line), rows[i]);
		at = online_social_put(line, at, sizeof(line), "\n");
	}
	if (at >= (int)sizeof(line) - 1)
		return 0;
	return online_social_queue(social, line, at);
}

void online_social_bye(social_client *social)
{
	if (social->queued + 5 < SOCIAL_QUEUE)
	{
		memcpy(social->queue + social->queued, "bye\n", 4);
		social->queued += 4;
	}
	social->failures = 0;
	social->waiting = 0;
	social->last -= 1000;
	social->quick = 1;
}

}
