/* Dhara - NAND flash management layer
 * Copyright (C) 2013 Daniel Beer <dlbeer@gmail.com>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#ifndef _ECC_BCH_H_
#define _ECC_BCH_H_

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


/* Bose-Chaudhuri-Hocquenghem error correcting codes, as described in:
 *
 * Hocquenghem, A. (September 1959), "Codes correcteurs d'erreurs",
 * Chiffres (in French) (Paris) 2: 147–156
 *
 * Bose, R. C.; Ray-Chaudhuri, D. K. (March 1960), "On A Class of Error
 * Correcting Binary Group Codes", Information and Control 3 (1): 68–79,
 * ISSN 0890-5401
 */
typedef uint64_t bch_poly_t;

typedef struct {
	/* Number of syndromes to compute when decoding */
	int		syns;

	/* Generator polynominal, in reciprocal form: LSB is
	 * highest-order term.
	 */
	bch_poly_t	generator;

	/* Generator degree */
	int		degree;

	/* Number of ECC bytes */
	int		ecc_bytes;
} ecc_bch_t;

/* Maximum number of ECC bytes (required for 4-bit codes). Some codes
 * require less than this.
 */
#define BCH_MAX_ECC		7

/* This is fixed. We must have that the number of bits in a chunk, plus
 * the number of bits of ECC, is less than the Galois field order. You
 * can supply chunks smaller than this.
 */
#define BCH_MAX_CHUNK_SIZE	(1023 - BCH_MAX_ECC)

/* BCH codes for 1, 2, 3 and 4-bit ECC */
extern const ecc_bch_t bch_1bit;
extern const ecc_bch_t bch_2bit;
extern const ecc_bch_t bch_3bit;
extern const ecc_bch_t bch_4bit;

/* Generate ECC bytes for the given page. */
void ecc_bch_generate(const ecc_bch_t *bch,
		  const uint8_t *chunk, size_t len,
		  uint8_t *ecc);

/* Verify the page. This doesn't correct data, but it's a cheaper
 * operation than syndrome calculation. Returns 0 on success or -1 if
 * the page requires correction.
 *
 * The ECC mask is constructed so that a fully erased page passes
 * verification.
 */
int ecc_bch_verify(const ecc_bch_t *bch,
	       const uint8_t *chunk, size_t len,
	       const uint8_t *ecc);

/* Correct errors. After correction, ecc_bch_verify() should be run again to
 * check for uncorrectable errors.
 */
void ecc_bch_repair(const ecc_bch_t *bch,
		uint8_t *chunk, size_t len, uint8_t *ecc);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_ECC_BCH_H_*/

