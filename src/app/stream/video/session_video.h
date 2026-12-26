#pragma once

#include <stdbool.h>

#include <Limelight.h>

struct VIDEO_STATS;
struct VIDEO_INFO;

extern struct AUDIO_INFO audio_stream_info;

/**
 * Tell the decode side whether video stats are being shown. Turning them on starts a new epoch, so snapshots
 * taken before that are recognisable as stale. Safe to call from any thread.
 */
void vdec_stats_set_enabled(bool enabled);

/** Current stats epoch; changes whenever stats are switched on and whenever a new stream starts. */
int vdec_stats_epoch(void);

/**
 * From the PC capturing the picture until the TV reports it on screen. Leaves out the controller, the game itself and
 * what the panel does afterwards.
 * @return milliseconds, or -1 if not known
 */
float vdec_total_latency(const struct VIDEO_STATS *stats, const struct VIDEO_INFO *info);

extern DECODER_RENDERER_CALLBACKS ss4s_dec_callbacks;

