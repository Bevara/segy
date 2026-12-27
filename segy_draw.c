/*
 *  SEG-Y seismic sections, revisions 0 to 2 - see segy_draw.h.
 *
 *  Time goes down and the traces are side by side. Of a volume, the section in the
 *  middle is drawn; the traces that are not one are drawn all together.
 */

#include "segy_draw.h"
#include "plot.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEFT 84
#define RIGHT 16
#define TOP 56
#define BOTTOM 14
#define MAX_W 1400
#define MAX_H 900

typedef struct
{
	size_t at;           /* of the samples */
	unsigned int n;
} Trace;

struct Segy
{
	const unsigned char *data;
	size_t size;
	int order;           /* 0: high byte first, 1: low byte first, 2: pairs of bytes swapped */
	int format, width;   /* the samples: code, and bytes of one */
	Trace *t;
	size_t nt, ct;
	double step;         /* milliseconds */
	size_t first, count; /* the traces drawn */
	int line, along;     /* where the headers have the number of the section and of its traces; 0 without */
	unsigned int ns;     /* the longest of them */
	int w, h;            /* the section, in pixels */
};

/* ---- file ---- */

static unsigned long long whole(const Segy *s, const unsigned char *p, int n)
{
	unsigned long long v = 0;
	int i;
	for (i = 0; i < n; i++)
		v = v << 8 | p[s->order == 1 ? n - 1 - i : s->order == 2 && n > 1 && n != 3 ? i ^ 1 : i];
	return v;
}

static int i32(const Segy *s, const unsigned char *p) { return (int)(unsigned int)whole(s, p, 4); }
static int i16(const Segy *s, const unsigned char *p) { return (short)whole(s, p, 2); }

static double sample(const Segy *s, const unsigned char *p)
{
	const unsigned long long u = whole(s, p, s->width);
	switch (s->format)
	{
	case 1: /* IBM: a sign, a power of 16, 24 bits */
		return ldexp((double)(u & 0xFFFFFF), 4 * ((int)(u >> 24 & 127) - 64) - 24) * (u >> 31 ? -1 : 1);
	case 5:
	{
		const unsigned int w = (unsigned int)u;
		float f;
		memcpy(&f, &w, 4);
		return f;
	}
	case 6:
	{
		double d;
		memcpy(&d, &u, 8);
		return d;
	}
	case 2: case 3: case 7: case 8: case 9:
		return s->width == 8 ? (double)(long long)u : u >> (8 * s->width - 1) ? (double)u - ldexp(1, 8 * s->width) : (double)u;
	default:
		return (double)u;
	}
}

size_t segy_traces(const Segy *s) { return s->nt; }
size_t segy_samples(const Segy *s, size_t t) { return s->t[t].n; }
double segy_sample(const Segy *s, size_t t, size_t i) { return sample(s, s->data + s->t[t].at + i * s->width); }

static const unsigned char *header(const Segy *s, size_t t) { return s->data + s->t[t].at - 240; }

static int read_traces(Segy *s, size_t at, unsigned int ns, int fixed, size_t extra)
{
	while (s->size - at >= 240)
	{
		const unsigned char *h = s->data + at;
		unsigned int n = (unsigned int)whole(s, h + 114, 2);
		const size_t left = s->size - at - 240;
		if (fixed || !n)
			n = ns;
		if (!n || left < extra)
			break;
		if (s->nt == s->ct)
		{
			const size_t cap = s->ct ? s->ct * 2 : 1024;
			Trace *more = realloc(s->t, cap * sizeof(Trace));
			if (!more)
				return SEGY_ERR_MEMORY;
			s->t = more;
			s->ct = cap;
		}
		/* the headers of a trace that has more than one come first */
		s->t[s->nt].at = at + 240 + extra;
		s->t[s->nt].n = n;
		if ((left - extra) / s->width < n)
		{
			/* a file cut short */
			if ((left - extra) / s->width == 0)
				break;
			s->t[s->nt].n = (unsigned int)((left - extra) / s->width);
			s->nt++;
			break;
		}
		s->nt++;
		at += 240 + extra + (size_t)n * s->width;
	}
	return s->nt ? SEGY_OK : SEGY_ERR_EMPTY;
}

/* The traces that have one number follow one another, for sections of eight traces
 * at least on average, two of them or more: the one in the middle. */
static int find_section(Segy *s, int line, int along)
{
	size_t i, runs = 1, k = 0, from = 0;
	for (i = 1; i < s->nt; i++)
		runs += i32(s, header(s, i) + line) != i32(s, header(s, i - 1) + line);
	if (runs < 2 || s->nt / runs < 8 || i32(s, header(s, 0) + along) == i32(s, header(s, 1) + along))
		return 0;
	for (i = 1; i <= s->nt; i++)
		if (i == s->nt || i32(s, header(s, i) + line) != i32(s, header(s, i - 1) + line))
		{
			if (k++ == runs / 2)
			{
				s->first = from;
				s->count = i - from;
				s->line = line;
				s->along = along;
				return 1;
			}
			from = i;
		}
	return 0;
}

/* The size on the picture: as it is, some times larger, or no more than the most. */
static int fit(size_t n, int least, int most)
{
	return n >= (size_t)most ? most : n >= (size_t)least ? (int)n : (int)n * ((least + (int)n - 1) / (int)n);
}

int segy_open(const unsigned char *data, size_t size, Segy **out, unsigned int *width, unsigned int *height)
{
	static const char bytes[17] = {0, 4, 4, 2, 0, 4, 8, 3, 1, 8, 4, 2, 8, 0, 0, 3, 1};
	static const unsigned char orders[3][4] = {{1, 2, 3, 4}, {4, 3, 2, 1}, {2, 1, 4, 3}};
	const unsigned char *b = data + 3200;
	Segy *s;
	size_t at = 3600, i, extra = 0;
	unsigned int ns;
	int k, texts, rev, fixed, err;
	*out = NULL;
	if (size < 3840)
		return SEGY_ERR_BITSTREAM;
	s = calloc(1, sizeof(*s));
	if (!s)
		return SEGY_ERR_MEMORY;
	s->data = data;
	s->size = size;
	/* said by the second revision, else told by what the samples are */
	for (k = 0; k < 3 && memcmp(b + 96, orders[k], 4); k++)
		;
	s->order = k < 3 ? k : 0;
	if (k == 3 && (whole(s, b + 24, 2) == 0 || whole(s, b + 24, 2) > 16))
		s->order = 1;
	s->format = (int)whole(s, b + 24, 2);
	err = SEGY_ERR_BITSTREAM;
	if (s->format < 1 || s->format > 16)
		goto fail;
	err = SEGY_ERR_VARIANT;
	s->width = bytes[s->format];
	if (!s->width)
		goto fail;
	rev = (int)whole(s, b + 300, 2) >> 8;
	ns = (unsigned int)whole(s, b + 20, 2);
	s->step = i16(s, b + 16) / 1000.0;
	texts = i16(s, b + 304);
	if (rev >= 2)
	{
		const int more = i32(s, b + 68);
		/* on two bytes since revision 2.1, on four before */
		const int two = i16(s, b + 306), heads = two || ((int)whole(s, b + 300, 2) & 255) ? two : i32(s, b + 306);
		const unsigned long long u = whole(s, b + 72, 8);
		double d;
		memcpy(&d, &u, 8);
		if (more > 0)
			ns = (unsigned int)more;
		if (isfinite(d) && d > 0 && d < 1e9)
			s->step = d / 1000;
		if (heads > 0 && heads < 1000)
			extra = (size_t)heads * 240;
	}
	/* more texts; files that do not say their revision have them too */
	if (texts > 0 && texts < 10000 && (rev >= 1 || (ns && at + (size_t)texts * 3200 < size && (size - at - (size_t)texts * 3200) % (240 + (size_t)ns * s->width) == 0)))
		at += (size_t)texts * 3200;
	else if (texts == -1)
	{
		/* as many as it takes, up to the one that says so, in EBCDIC or ASCII */
		static const unsigned char end[2][8] = {{'(', '(', 'S', 'E', 'G', ':', ' ', 'E'}, {0x4D, 0x4D, 0xE2, 0xC5, 0xC7, 0x7A, 0x40, 0xC5}};
		size_t to;
		for (to = at; to + 3200 <= size && memcmp(data + to, end[0], 8) && memcmp(data + to, end[1], 8); to += 3200)
			;
		if (to + 3200 <= size)
			at = to + 3200;
	}
	err = SEGY_ERR_BITSTREAM;
	if (at > size)
		goto fail;
	fixed = ns && ((rev >= 1 && i16(s, b + 302) == 1) || (size - at) % (240 + extra + (size_t)ns * s->width) == 0);
	err = read_traces(s, at, ns, fixed, extra);
	if (err != SEGY_OK)
		goto fail;
	if (!(s->step > 0))
		s->step = i16(s, header(s, 0) + 116) / 1000.0;

	s->count = s->nt;
	if (s->nt > 16 && !find_section(s, 188, 192))
		find_section(s, 192, 188);
	for (i = 0; i < s->count; i++)
		if (s->t[s->first + i].n > s->ns)
			s->ns = s->t[s->first + i].n;
	s->w = fit(s->count, 700, MAX_W);
	s->h = fit(s->ns, 450, MAX_H);
	*width = (unsigned int)(LEFT + s->w + RIGHT);
	*height = (unsigned int)(TOP + s->h + BOTTOM);
	*out = s;
	return SEGY_OK;
fail:
	segy_close(s);
	return err;
}

void segy_close(Segy *s)
{
	if (!s)
		return;
	free(s->t);
	free(s);
}

/* ---- picture ---- */

static int by_value(const void *a, const void *b)
{
	const float p = *(const float *)a, q = *(const float *)b;
	return p < q ? -1 : p > q;
}

/* What 99 % of the samples are within. */
static int range(const Segy *s, double *lo, double *hi)
{
	const double total = (double)s->count * s->ns;
	const size_t step = (size_t)(total / 200000) + 1;
	float *v = malloc(((size_t)(total / (double)step) + s->count + 1) * sizeof(float));
	size_t n = 0, t, i = 0;
	if (!v)
		return SEGY_ERR_MEMORY;
	for (t = 0; t < s->count; t++)
	{
		const Trace *r = &s->t[s->first + t];
		for (; i < r->n; i += step)
		{
			const double x = segy_sample(s, s->first + t, i);
			/* what was muted says nothing */
			if (isfinite(x) && x != 0)
				v[n++] = (float)x;
		}
		i -= r->n < i ? r->n : i;
	}
	*lo = *hi = 0;
	if (n)
	{
		qsort(v, n, sizeof(float), by_value);
		*lo = v[n / 200];
		*hi = v[n - 1 - n / 200];
	}
	free(v);
	return SEGY_OK;
}

static void shade(double t, const unsigned char (*ramp)[3], int n, unsigned char *px)
{
	int i, k;
	t = !(t > 0) ? 0 : t >= 1 ? 1 : t;
	t *= n - 1;
	i = t >= n - 1 ? n - 2 : (int)t;
	for (k = 0; k < 3; k++)
		px[k] = (unsigned char)(ramp[i][k] + (t - i) * (ramp[i + 1][k] - ramp[i][k]) + 0.5);
}

/* A trace at a place between two samples, or the mean of what a pixel covers. */
static double trace_at(const Segy *s, size_t t, double from, double to)
{
	const Trace *r = &s->t[s->first + t];
	double sum = 0;
	size_t i, n = 0;
	if (to - from <= 1)
	{
		const double y = (from + to) / 2 - 0.5;
		const size_t a = y <= 0 ? 0 : (size_t)y;
		double v;
		if (a >= r->n)
			return NAN;
		v = segy_sample(s, s->first + t, a);
		if (y > (double)a && a + 1 < r->n)
			v += (segy_sample(s, s->first + t, a + 1) - v) * (y - (double)a);
		return v;
	}
	for (i = (size_t)from; (double)i < to && i < r->n; i++, n++)
		sum += segy_sample(s, s->first + t, i);
	return n ? sum / n : NAN;
}

int segy_draw(Segy *s, unsigned char *rgb)
{
	/* reflections go both ways: blue, white, red. Speeds and the like do not. */
	static const unsigned char both[5][3] = {{10, 30, 110}, {60, 120, 215}, {250, 250, 250}, {225, 85, 60}, {120, 10, 20}};
	static const unsigned char one[5][3] = {{68, 1, 84}, {59, 82, 139}, {33, 145, 140}, {94, 201, 98}, {253, 231, 37}};
	const double px = (double)s->count / s->w, py = (double)s->ns / s->h;
	Plot p;
	double lo, hi, t, step, start, *near[2];
	size_t in[2] = {(size_t)-1, (size_t)-1};
	char b[128];
	int x, y, err, sign, last = -1000;

	p.px = rgb;
	p.w = LEFT + s->w + RIGHT;
	p.h = TOP + s->h + BOTTOM;
	err = range(s, &lo, &hi);
	if (err != SEGY_OK)
		return err;
	sign = lo < 0 && hi > 0;
	if (sign)
	{
		hi = plot_max(hi, -lo);
		lo = -hi;
	}
	plot_clear(&p, 0xFFFFFF);

	/* two traces at a time, of the height of the picture */
	near[0] = malloc((size_t)s->h * 2 * sizeof(double));
	if (!near[0])
		return SEGY_ERR_MEMORY;
	near[1] = near[0] + s->h;
	for (x = 0; x < s->w; x++)
	{
		const double at = px >= 1 ? floor(x * px) : plot_max(0, (x + 0.5) * px - 0.5);
		const size_t a = (size_t)at, c[2] = {a, a + 1 < s->count ? a + 1 : a};
		const double f = at - (double)a;
		int k;
		for (k = 0; k < 2; k++)
			if (in[k] != c[k])
			{
				if (!k && in[1] == c[0])
				{
					double *w = near[0];
					near[0] = near[1];
					near[1] = w;
					in[0] = in[1];
					in[1] = (size_t)-1;
					continue;
				}
				for (y = 0; y < s->h; y++)
					near[k][y] = trace_at(s, c[k], y * py, (y + 1) * py);
				in[k] = c[k];
			}
		for (y = 0; y < s->h; y++)
		{
			double v = near[0][y];
			unsigned char *q = p.px + ((size_t)(TOP + y) * p.w + LEFT + x) * 3;
			if (f > 0 && isfinite(near[1][y]))
				v = isfinite(v) ? v + (near[1][y] - v) * f : v;
			if (!isfinite(v))
				q[0] = q[1] = q[2] = 225;
			else
				shade(hi > lo ? (v - lo) / (hi - lo) : 0.5, sign ? both : one, 5, q);
		}
	}
	free(near[0] < near[1] ? near[0] : near[1]);

	/* time on the left, from the delay before the first sample */
	start = i16(s, header(s, s->first) + 108);
	if (s->step > 0)
	{
		const double end = start + s->ns * s->step;
		step = plot_step(end - start, s->h / 60);
		for (t = ceil(start / step) * step; t < end; t += step)
		{
			y = TOP + (int)((t - start) / s->step / py);
			snprintf(b, sizeof(b), "%g", fabs(t) < step / 1000 ? 0 : t);
			if (y >= TOP + s->h)
				break;
			plot_box(&p, LEFT - 6, y, 6, 1, 0x444444);
			plot_text(&p, LEFT - 10 - plot_text_width(b), y + 7 > TOP + s->h ? TOP + s->h - 12 : y - 6, b, 0x444444);
		}
		plot_text(&p, 8, TOP - 22, "ms", 0x444444);
	}
	/* the traces above */
	step = plot_step((double)s->count, s->w / 110);
	if (step < 1)
		step = 1;
	for (t = 0; t < (double)s->count; t += step)
	{
		x = LEFT + (int)((t + 0.5) / px);
		if (s->along)
			snprintf(b, sizeof(b), "%d", i32(s, header(s, s->first + (size_t)t) + s->along));
		else
			snprintf(b, sizeof(b), "%.0f", t + 1);
		plot_box(&p, x, TOP - 6, 1, 6, 0x444444);
		y = x - plot_text_width(b) / 2;
		if (y > last + 8 && y + plot_text_width(b) <= p.w)
		{
			plot_text(&p, y, TOP - 22, b, 0x444444);
			last = y + plot_text_width(b);
		}
	}
	if (s->line)
		snprintf(b, sizeof(b), "%s %d (%d to %d)   %zu traces, %u samples", s->line == 188 ? "inline" : "crossline", i32(s, header(s, s->first) + s->line),
		         i32(s, header(s, 0) + s->line), i32(s, header(s, s->nt - 1) + s->line), s->count, s->ns);
	else
		snprintf(b, sizeof(b), "%zu traces, %u samples", s->count, s->ns);
	plot_text(&p, 8, 8, b, 0x222222);
	return SEGY_OK;
}
