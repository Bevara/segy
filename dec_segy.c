/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / SEG-Y filter: seismic sections, drawn as one picture.
 *
 *  The reader (segy_draw.c) has no GPAC dependency, see segy_draw.h.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>

#include "segy_draw.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;
} GF_SegyDecCtx;

/* Announced before the file is read, then corrected: the graph is resolved
 * from the size and the pixel format. */
#define DEFAULT_WIDTH 800
#define DEFAULT_HEIGHT 520

static void segydec_set_size(GF_FilterPid *opid, u32 width, u32 height)
{
	gf_filter_pid_set_property(opid, GF_PROP_PID_WIDTH, &PROP_UINT(width));
	gf_filter_pid_set_property(opid, GF_PROP_PID_HEIGHT, &PROP_UINT(height));
	gf_filter_pid_set_property(opid, GF_PROP_PID_STRIDE, &PROP_UINT(width * 3));
}

static GF_Err segydec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_SegyDecCtx *ctx = (GF_SegyDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));
	segydec_set_size(ctx->opid, DEFAULT_WIDTH, DEFAULT_HEIGHT);

	return GF_OK;
}

static GF_Err segydec_error(int err)
{
	const char *why = err == SEGY_ERR_MEMORY ? "Not enough memory" : err == SEGY_ERR_VARIANT ? "Samples of a kind that is not read (fixed point with gain)" : err == SEGY_ERR_EMPTY ? "No trace in this file" : "Truncated or damaged file";
	GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[SegyDec] %s\n", why));
	return err == SEGY_ERR_MEMORY ? GF_OUT_OF_MEM : err == SEGY_ERR_BITSTREAM ? GF_NON_COMPLIANT_BITSTREAM : GF_NOT_SUPPORTED;
}

static GF_Err segydec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck = NULL;
	Segy *img = NULL;
	const u8 *data;
	u8 *output;
	u32 size;
	unsigned int width = 0, height = 0;
	int err;
	GF_SegyDecCtx *ctx = (GF_SegyDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}

	err = segy_open(data, size, &img, &width, &height);
	if (err == SEGY_OK)
	{
		segydec_set_size(ctx->opid, width, height);
		dst_pck = gf_filter_pck_new_alloc(ctx->opid, width * height * 3, &output);
		err = dst_pck ? segy_draw(img, output) : SEGY_ERR_MEMORY;
	}
	/* It points into the packet. */
	segy_close(img);
	gf_filter_pid_drop_packet(ctx->ipid);
	if (err != SEGY_OK)
	{
		if (dst_pck)
			gf_filter_pck_discard(dst_pck);
		return segydec_error(err);
	}

	gf_filter_pck_set_cts(dst_pck, 0);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);

	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

/* No MIME type here: a filter that has some is only given the files that come with
 * one of them, and web servers have types of their own for these. */
static const GF_FilterCapability SegyDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "sgy|segy"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister SegyDecRegister = {
	.name = "segydec",
	GF_FS_SET_DESCRIPTION("SEG-Y seismic viewer")
		GF_FS_SET_HELP("This filter draws the traces of SEG-Y seismic files as one picture, with a time scale: all the traces side by side, or the middle section of a volume. What goes both ways is drawn from blue to red, and what does not (speeds) from violet to yellow.")
			.private_size = sizeof(GF_SegyDecCtx),
	SETCAPS(SegyDecCaps),
	.configure_pid = segydec_configure_pid,
	.process = segydec_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE segydec_register(GF_FilterSession *session)
{
	return &SegyDecRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_segydec(void) {
    gf_filter_auto_register("segydec", segydec_register);
}
