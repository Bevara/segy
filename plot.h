/*
 *  A picture and what is written on it. The same files are in the filters edf and
 *  segy. C library only.
 */

#ifndef _PLOT_H_
#define _PLOT_H_

typedef struct
{
	unsigned char *px;   /* RGB */
	int w, h;
} Plot;

#define PLOT_CHAR_W 12   /* of a character, with the space after it */
#define PLOT_CHAR_H 14

void plot_clear(Plot *p, unsigned int rgb);
/* a: from 0 to 1, how much of the pixel is covered */
void plot_mix(Plot *p, int x, int y, unsigned int rgb, double a);
void plot_box(Plot *p, int x, int y, int w, int h, unsigned int rgb);
/* fmax() and fmin() are not in the solvers. */
static inline double plot_max(double a, double b) { return a > b ? a : b; }
static inline double plot_min(double a, double b) { return a < b ? a : b; }

/* Characters that are not ASCII are drawn as a question mark. */
void plot_text(Plot *p, int x, int y, const char *s, unsigned int rgb);
int plot_text_width(const char *s);
/* A round step, 1, 2 or 5 and zeros, for at most n of them in a range. */
double plot_step(double range, int n);

#endif
