/* Render-only material selection for the non-Mute City circuits. */
#ifndef FZGX_MAIN_CX_SURFACES_H
#define FZGX_MAIN_CX_SURFACES_H

#include "dol/avload.h"

u8 cx_surface_kind(s32 course, const char* name, u16 slot);
void cx_surfaces_prepare(s32 course, Gma* stage);

#endif
