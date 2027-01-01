/* Courses whose stage and background models have matching CX materials. */
#ifndef FZGX_MAIN_CX_COURSES_H
#define FZGX_MAIN_CX_COURSES_H

static inline BOOL cx_course_mute_city(s32 course) {
    return course == 1 || course == 3 || course == 36;
}

/* Match the race archives, not the venue. Story and test stages can reuse
 * backgrounds with entirely different geometry and texture slots. */
static inline BOOL cx_course_other(s32 course) {
    switch (course) {
    case 16: case 26: case 8: case 5:           /* Ruby */
    case 14: case 7: case 11: case 13:         /* Sapphire */
    case 15: case 10: case 29: case 9: case 27: /* Emerald */
    case 24: case 25: case 17: case 21: case 28: /* Diamond */
    case 31: case 32: case 33: case 34: case 35: /* AX */
        return TRUE;
    default:
        return FALSE;
    }
}

static inline BOOL cx_course_supported(s32 course) {
    return cx_course_mute_city(course) || cx_course_other(course);
}

#endif
