// Full-screen postprocessing on the fixed render target. GPL version 2 or later.
#ifndef ARMAGETRON_FIXED_FRAME_H
#define ARMAGETRON_FIXED_FRAME_H

#include "rGL.h"

#ifdef HAVE_GLEW
// The caller supplies an equally sized RGBA8 texture and overwrites the
// lower rows. Keep any remaining rows, then exchange the two images.
// On success the caller owns the previous colour attachment.
bool sr_ExchangeFixedColour(GLuint& texture, GLint const* viewport, int preserveFromRow);
#endif
#endif
