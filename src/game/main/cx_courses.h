/* Courses whose stage and background models have matching CX materials. */
#ifndef FZGX_MAIN_CX_COURSES_H
#define FZGX_MAIN_CX_COURSES_H

static inline BOOL cx_course_mute_city(s32 course) {
    return course == 1 || course == 3 || course == 36;
}

/* Chapter 7 shares bg_mut, but has its own stage and road texture slots. */
static inline BOOL cx_mute_city_background(s32 course) {
    return cx_course_mute_city(course) || course == 43;
}

/* The rail mesh and its emissive surface must match the same texture.
 * The simulator shares the rails, but has its own skyline. */
static inline u16 cx_neon_rail_slot(s32 course) {
    switch (course) {
    case 1:  return 3;
    case 3:  return 12;
    case 36: return 5;
    case 37: return 21;
    case 43: return 16;
    default: return 0;
    }
}

/* Match the stage archive. Test stages can reuse the same venue. */
static inline BOOL cx_course_other(s32 course) {
    switch (course) {
    case 16: case 26: case 8: case 5:           /* Ruby */
    case 14: case 7: case 11: case 13:         /* Sapphire */
    case 15: case 10: case 29: case 9: case 27: /* Emerald */
    case 24: case 25: case 17: case 21: case 28: /* Diamond */
    case 31: case 32: case 33: case 34: case 35: /* AX */
    case 37: case 38: case 39: case 40: case 41: /* Story 1–5 */
    case 42: case 43: case 44: case 45:         /* Story 6–9 */
        return TRUE;
    default:
        return FALSE;
    }
}

static inline BOOL cx_course_supported(s32 course) {
    return cx_course_mute_city(course) || cx_course_other(course);
}

/* The canyon has no mirror surfaces. Skip the whole deck capture there.
 * The cockpit takes its own light sample from the driver's view. */
static inline BOOL cx_course_mirror(s32 course) {
    return course != 38 && cx_course_supported(course);
}

#endif
