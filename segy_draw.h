/*
 *  SEG-Y seismic sections, drawn - called by dec_segy.c. No dependency on GPAC or
 *  emscripten: it also builds natively.
 */

#ifndef _SEGY_DRAW_H_
#define _SEGY_DRAW_H_

#include <stddef.h>

#define SEGY_OK             0
#define SEGY_ERR_MEMORY    -1
#define SEGY_ERR_BITSTREAM -2
#define SEGY_ERR_VARIANT   -3   /* samples that are not read */
#define SEGY_ERR_EMPTY     -4

typedef struct Segy Segy;

/* data must stay as it is until segy_close(). */
int segy_open(const unsigned char *data, size_t size, Segy **segy, unsigned int *width, unsigned int *height);
/* rgb: width x height x 3 bytes */
int segy_draw(Segy *segy, unsigned char *rgb);
void segy_close(Segy *segy);

/* For a check against another reader: the traces of the file. */
size_t segy_traces(const Segy *segy);
size_t segy_samples(const Segy *segy, size_t trace);
double segy_sample(const Segy *segy, size_t trace, size_t i);

#endif
