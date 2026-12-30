/*
 * Interface of the QCELP-13 decoder in qcelpdec.c.
 *
 * Copyright (C) 2026 SafeTelecom
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef KOSHEROS_QCELP_DECODER_H
#define KOSHEROS_QCELP_DECODER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 20 ms at 8 kHz, one channel. */
#define QCELP_SAMPLES_PER_FRAME 160
#define QCELP_SAMPLE_RATE 8000

typedef struct QcelpDecoder QcelpDecoder;

QcelpDecoder *qcelp_decoder_create(void);
void qcelp_decoder_destroy(QcelpDecoder *decoder);

/** Forget everything decoded so far. */
void qcelp_decoder_reset(QcelpDecoder *decoder);

/** Bytes that follow the rate byte of a frame, or -1 when the rate carries no speech. */
int qcelp_payload_size(int rate);

/**
 * Decode one frame. A rate outside 0 to 4, or a payload that is too short, is played as an erased
 * frame: the decoder fades out what came before. Samples are nominally between -1 and 1.
 */
void qcelp_decoder_decode(QcelpDecoder *decoder, int rate, const uint8_t *data, size_t size,
                          float samples[QCELP_SAMPLES_PER_FRAME]);

#ifdef __cplusplus
}
#endif

#endif
