#ifndef LILT_TRACK_INTERNAL_H
#define LILT_TRACK_INTERNAL_H
#include "progress.h"
#include "presenter.h"

/* Internal constructors for the two-track clock. Both use the canonical
 * video/container MIME for framing; an isolated helper separately requires
 * exactly one stream of the requested kind when single_track is TRUE. */
LiltProgress *lilt_progress_open_role(const char *container,gboolean audio,
                                      gboolean single_track,GError **err);
LiltPresenter *lilt_presenter_open_role(const char *container,gboolean audio,
                                        gboolean single_track,GError **err);
/* Atomic snapshot of output and producer readiness at one presentation time. */
LiltPresentationState lilt_presenter_sample(LiltPresenter *p,gint64 now,
                                             LiltPresentation *out,gboolean *quiet);
#endif
