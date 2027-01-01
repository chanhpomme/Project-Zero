/* Render-only verge lighting for Mute City. */
#ifndef FZGX_MAIN_CX_TWIST_GEOMETRY_H
#define FZGX_MAIN_CX_TWIST_GEOMETRY_H

void cx_twist_geometry_prepare(s32 course);
void cx_twist_geometry_draw(void);
void cx_twist_lighting(GXPortCockpit* panel, const Vec* eye, const Mtx view);

#endif
