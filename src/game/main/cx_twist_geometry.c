/* Fit lamps to Mute City's metal sills and dark channels behind both additive
 * light strips. Read the original meshes without modifying the course. */
#include "game.h"
#include "main/cx_twist_geometry.h"
#include "main/cx_courses.h"
#include "main/background.h"
#include "main/font.h"
#include "main/stcoli.h"
#include "dol/avload.h"
#include "dol/gxutil.h"

enum { MAX_LAMPS = 900, RINGS = 5, VERTICES_PER_LAMP = 4 * (4 * (RINGS - 1) + 1) };
_Static_assert(MAX_LAMPS * VERTICES_PER_LAMP <= 65535, "GXBegin takes a 16-bit vertex count");
enum { MAX_RAIL_TRIANGLES = 3200 };
_Static_assert(MAX_RAIL_TRIANGLES * 3 <= 65535, "GXBegin takes a 16-bit vertex count");

typedef struct Lamp {
    Vec center;
    u32 area_mask;
    Vec ring[RINGS][4];
} Lamp;

typedef struct RailFace {
    Vec center;
    f32 radius;
    u32 area_mask;
    Vec corners[3];
    u32 colors[3];
} RailFace;

/* Bounded local copy of the positions, with no pointers into the stage archive. */
static Lamp s_lamps[MAX_LAMPS];
static u32 s_count;
static RailFace s_rails[MAX_RAIL_TRIANGLES];
static u32 s_rail_count;

typedef struct Tube {
    Vec a, b;
    u32 areas;
    BOOL upper;
} Tube;
static Tube s_tubes[MAX_RAIL_TRIANGLES];
static u32 s_tube_count;

/* Serial Gaps and Sonic Oval have 1.5 m vertical skirts and sills of the same
 * width. Only the top edge shares vertices with the red shoulder. The largest
 * model has 272 shoulder vertices, including duplicates at strip boundaries. */
typedef struct Kerb {
    Vec points[288];
    u32 count;
} Kerb;

typedef enum StripKind { STRIP_SILL, STRIP_RAIL, STRIP_KERB } StripKind;

static Vec offset(Vec p, Vec axis, f32 d) {
    return (Vec){p.x + axis.x * d, p.y + axis.y * d, p.z + axis.z * d};
}

/* Subdivide long straight sections so the light spacing stays close to the bends.
 * The strip direction reverses between sides. Use the surface normal to choose up. */
static void add_span(Vec start, Vec end, Vec across, Vec normal, u32 areas, const Vec* prev_across) {
    Vec along;
    PSVECSubtract(&end, &start, &along);
    f32 length = PSVECMag(&along);
    /* Section 09 of Serial Gaps has a continuous 570 m straight. */
    if (!(length >= 5.0f && length < (prev_across ? 600.0f : 100.0f))) return;
    Vec direction;
    PSVECNormalize(&along, &direction);
    u32 count = (u32)ceilf(length / 30.0f);
    f32 step = length / count;
    f32 half_length = MIN(step * 0.21f, 4.1f);
    for (u32 i = 0; i < count && s_count < MAX_LAMPS; i++) {
        Vec up, axis = across;
        f32 scale = 1.0f;
        if (prev_across) {
            /* Follow the changing bank on Sonic Oval and taper the mounting
             * foot where the Serial Gaps sill narrows from 2 m to 1 m. */
            Vec delta;
            PSVECSubtract(&across, prev_across, &delta);
            axis = offset(*prev_across, delta, (i + 0.5f) / count);
            f32 span = PSVECMag(&axis);
            scale = MIN(1.0f, span / 1.6f);
        }
        PSVECCrossProduct(&along, &axis, &up);
        if (PSVECMag(&up) < 1.0f) continue;
        PSVECNormalize(&up, &up);
        if (PSVECDotProduct(&up, &normal) < 0.0f) PSVECScale(&up, &up, -1.0f);
        PSVECNormalize(&axis, &axis);
        Lamp* lamp = &s_lamps[s_count++];
        lamp->center = offset(start, direction, (i + 0.5f) * step);
        lamp->area_mask = areas;
        /* Recessed foot, polished lower chamfer, amber lens and tapered crown. */
        static const f32 height[RINGS] = {-0.08f, 0.07f, 0.14f, 0.53f, 0.61f};
        static const f32 width[RINGS] = {0.73f, 0.73f, 0.67f, 0.60f, 0.48f};
        static const f32 extent[RINGS] = {1.00f, 0.96f, 0.79f, 0.73f, 0.69f};
        for (u32 k = 0; k < RINGS; k++) {
            Vec center = offset(lamp->center, up, height[k] * scale);
            Vec a = offset(center, direction, -half_length * extent[k]);
            Vec b = offset(center, direction,  half_length * extent[k]);
            lamp->ring[k][0] = offset(a, axis, -width[k] * scale);
            lamp->ring[k][1] = offset(a, axis,  width[k] * scale);
            lamp->ring[k][2] = offset(b, axis,  width[k] * scale);
            lamp->ring[k][3] = offset(b, axis, -width[k] * scale);
        }
    }
}

static Vec read_vec(const u8* p) {
    /* avdisp_build_meshes has converted the display lists to native byte order.
     * The strip headers and vertex records aren't necessarily aligned. */
    Vec v;
    memcpy(&v, p, sizeof(v));
    return v;
}

/* Preserve the rail's split strips and clipped triangles near the tunnel.
 * The authored normals face the road. Recess each channel 4 cm behind the
 * light, with a cooler sky-facing edge above the shadowed underside. */
static void add_rail(const u8* p, size_t stride, u32 count, u32 areas) {
    for (u32 i = 2; i < count && s_rail_count < MAX_RAIL_TRIANGLES; i++, p += stride) {
        RailFace* face = &s_rails[s_rail_count];
        face->area_mask = areas;
        face->center = (Vec){0};
        u32 upper = 0;
        f32 uv[3];
        for (u32 j = 0; j < 3; j++) {
            const u8* v = p + j * stride;
            f32 y;
            memcpy(&y, v + stride - 20, sizeof(y)); /* V of the first of three UV sets */
            uv[j] = y;
            if (y < 0.5f) upper++;
            face->corners[j] = offset(read_vec(v), read_vec(v + 12), -0.04f);
            face->colors[j] = y < 0.176f || (y > 0.5f && y < 0.824f) ? 0x2B0D1BFF : 0x0F0610FF;
            face->center = offset(face->center, face->corners[j], 1.0f / 3.0f);
        }
        /* A single strip in section 04 also spans the transparent gap. */
        if (upper != 0 && upper != 3) continue;
        /* Intersect the actual strip with the two emitting centrelines
         * from cx_twist_barrier. The diagonal splits each span in two. */
        const f32 line = upper ? 0.176f : 0.824f;
        Vec ends[2];
        u32 n = 0;
        for (u32 j = 0; j < 3; j++) {
            u32 k = (j + 1) % 3;
            if ((uv[j] < line) == (uv[k] < line)) continue;
            Vec a = read_vec(p + j * stride), b = read_vec(p + k * stride), step;
            PSVECSubtract(&b, &a, &step);
            ends[n++] = offset(a, step, (line - uv[j]) / (uv[k] - uv[j]));
        }
        if (n == 2) s_tubes[s_tube_count++] = (Tube){ends[0], ends[1], areas, upper != 0};
        face->radius = 0.0f;
        for (u32 j = 0; j < 3; j++) {
            Vec d;
            PSVECSubtract(&face->corners[j], &face->center, &d);
            f32 r = PSVECMag(&d);
            face->radius = MAX(r, face->radius);
        }
        s_rail_count++;
    }
}

static BOOL is_sill_pair(const u8* v, size_t stride, f32 width, const Kerb* kerb) {
    if (!kerb) return fabsf(width - 1.6f) <= 0.02f; /* Twist Road */
    if (width < 0.95f || width > 2.05f) return FALSE;
    f32 u0, u1;
    memcpy(&u0, v + stride - 8, sizeof(u0));
    memcpy(&u1, v + 2 * stride - 8, sizeof(u1));
    if (fabsf(u1 - u0) < 0.9f) return FALSE; /* cross-course end caps */
    Vec a = read_vec(v), b = read_vec(v + stride);
    for (u32 i = 0; i < kerb->count; i++) {
        Vec d;
        PSVECSubtract(&a, &kerb->points[i], &d);
        if (PSVECDotProduct(&d, &d) < 0.0001f) return TRUE;
        PSVECSubtract(&b, &kerb->points[i], &d);
        if (PSVECDotProduct(&d, &d) < 0.0001f) return TRUE;
    }
    return FALSE;
}

static void read_strips(GmaMesh* mesh, u32 areas, StripKind kind, Kerb* kerb) {
    u32 attrs = (1u << GX_VA_POS) | (1u << GX_VA_NRM) | (1u << GX_VA_TEX0);
    if (kind != STRIP_SILL) attrs |= 1u << GX_VA_TEX1;
    if (kind == STRIP_RAIL) attrs |= 1u << GX_VA_TEX2;
    const u32 color = 1u << GX_VA_CLR0;
    if ((mesh->vtx_attrs & ~color) != attrs || !mesh->dl_data) return;
    size_t stride = (kind == STRIP_RAIL ? 48 : kind == STRIP_KERB ? 40 : 32) + ((mesh->vtx_attrs & color) ? 4 : 0);
    const u8* p = gma_mesh_display_lists(mesh);
    const u8* end = p + mesh->dl_size[0] + mesh->dl_size[1];
    while (p < end) {
        u8 command = *p++;
        if (command == 0) continue;
        if (command != GX_TRIANGLESTRIP || end - p < 2) return;
        u16 count;
        memcpy(&count, p, sizeof(count));
        p += 2;
        if (count * stride > (size_t)(end - p)) return;
        if (kind == STRIP_KERB) {
            for (u32 i = 0; i < count && kerb->count < ARRAY_COUNT(kerb->points); i++) {
                kerb->points[kerb->count++] = read_vec(p + i * stride);
            }
            p += count * stride;
            continue;
        }
        if (kind == STRIP_RAIL) {
            add_rail(p, stride, count, areas);
            p += count * stride;
            continue;
        }
        /* Resync at the first complete pair, skipping any lone vertex. */
        Vec previous = {0}, prev_across = {0};
        BOOL linked = FALSE;
        for (size_t i = 0; i + 1 < count; i++) {
            const u8* v = p + i * stride;
            Vec a = read_vec(v), b = read_vec(v + stride), across;
            PSVECSubtract(&b, &a, &across);
            if (!is_sill_pair(v, stride, PSVECMag(&across), kerb)) {
                linked = FALSE;
                continue;
            }
            Vec mid = offset(a, across, 0.5f);
            if (linked) add_span(previous, mid, across, read_vec(v + 12), areas, kerb ? &prev_across : NULL);
            previous = mid;
            prev_across = across;
            linked = TRUE;
            i++;
        }
        p += count * stride;
    }
}

void cx_twist_geometry_prepare(s32 course_id) {
    s_count = 0;
    s_rail_count = 0;
    s_tube_count = 0;
    const ColiCourse* course = g_coli_course;
    const u16 rail_slot = cx_neon_rail_slot(course_id);
    if (!course || !rail_slot) return;
    const char prefix[] = {'C', '0' + course_id / 10, '0' + course_id % 10, '_'};
    const BOOL rails_only = !cx_course_mute_city(course_id);
    const u16 sill_slot = course_id == 1 ? 10 : 16;
    /* These static roads use world coordinates. A template can be referenced
     * with several visibility masks, so combine them and build it once. */
    for (s32 i = 0; i < course->template_count; i++) {
        const ColiObjectTemplate* tmpl = &course->templates[i];
        if (!tmpl->lod_count || !tmpl->lods || !tmpl->lods[0].name) continue;
        const char* name = tmpl->lods[0].name;
        if (strncmp(name, prefix, 4) != 0) continue;
        BOOL rail = strncmp(name + 4, "GUARDRAIL", 9) == 0;
        /* Story sill lamps are fitted separately by cx_verges. */
        if (rails_only && !rail) continue;
        if (!rail && strncmp(name + 4, "ROAD", 4) != 0) continue;
        GmaModel* model = tmpl->lods[0].model;
        if (!model || !gma_model_is_native(model) || (model->flags & (GMA_MODEL_EFFECTIVE | GMA_MODEL_16BIT))) continue;
        u32 areas = 0;
        for (s32 j = 0; j < course->object_count; j++) {
            if (course->objects[j].tmpl == tmpl) areas |= course->objects[j].area_mask;
        }
        /* ROAD08 and GUARDRAIL08 are interchanged on Serial Gaps. Use the
         * actual material slots to identify both surfaces on the new courses. */
        Kerb kerb;
        kerb.count = 0;
        if (course_id != 1 && !rails_only) {
            GmaMesh* mesh = gma_model_first_mesh(model);
            for (u32 j = 0; j < model->opaque_mesh_count; j++, mesh = gma_mesh_next(mesh)) {
                if (mesh->tex_count && mesh->tex_index[0] < model->tex_count &&
                    gma_model_textures(model)[mesh->tex_index[0]].tpl_index == 15) {
                    read_strips(mesh, areas, STRIP_KERB, &kerb);
                }
            }
        }
        GmaMesh* mesh = gma_model_first_mesh(model);
        u32 meshes = model->opaque_mesh_count + model->translucent_mesh_count;
        for (u32 j = 0; j < meshes; j++, mesh = gma_mesh_next(mesh)) {
            if (!mesh->tex_count || mesh->tex_index[0] >= model->tex_count) continue;
            u16 slot = gma_model_textures(model)[mesh->tex_index[0]].tpl_index;
            if (slot == rail_slot && (course_id != 1 || rail)) {
                read_strips(mesh, areas, STRIP_RAIL, NULL);
            } else if (!rails_only && slot == sill_slot && j < model->opaque_mesh_count && (course_id != 1 || !rail)) {
                read_strips(mesh, areas, STRIP_SILL, course_id == 1 ? NULL : &kerb);
            }
        }
    }
}

/* The camera frustum can already have passed a lamp that still lights the
 * cockpit. Integrate the nearby emitters on both sides of the eye instead
 * of using only the triangles visible through the windscreen. */
static Vec view_direction(const Mtx view, Vec p) {
    return (Vec){view[0][0] * p.x + view[0][1] * p.y + view[0][2] * p.z,
                 view[1][0] * p.x + view[1][1] * p.y + view[1][2] * p.z,
                 view[2][0] * p.x + view[2][1] * p.y + view[2][2] * p.z};
}

static void accumulate(f32 out[4], Vec v, f32 power) {
    out[0] += v.x * power;
    out[1] += v.y * power;
    out[2] += v.z * power;
    out[3] += power;
}

void cx_twist_lighting(GXPortCockpit* panel, const Vec* eye, const Mtx view) {
    /* Integrate inverse-square falloff along finite lines. Sum the first
     * directional moment and tangent of each tube, avoiding jumps between
     * neighbouring triangles as the closest point crosses a joint. */
    for (u32 i = 0; i < s_tube_count; i++) {
        const Tube* tube = &s_tubes[i];
        if (!(tube->areas & g_bg_work.area_mask)) continue;
        Vec a, axis;
        PSVECSubtract(&tube->a, eye, &a);
        PSVECSubtract(&tube->b, &tube->a, &axis);
        if (PSVECDotProduct(&a, &a) > 250.0f * 250.0f) continue;
        f32 len = PSVECMag(&axis);
        if (!(len > 0.001f && len < 500.0f)) continue;
        PSVECScale(&axis, &axis, 1.0f / len);
        Vec tangent = view_direction(view, axis);
        if (tangent.z > 0) PSVECScale(&tangent, &tangent, -1.0f);
        u32 steps = (u32)ceilf(len / 3.0f);
        f32 step = len / steps;
        for (u32 j = 0; j < steps; j++) {
            Vec p = offset(a, axis, (j + 0.5f) * step);
            f32 d2 = PSVECDotProduct(&p, &p);
            if (d2 >= 14400.0f || d2 < 0.0001f) continue;
            Vec dir = view_direction(view, p);
            PSVECScale(&dir, &dir, 1.0f / sqrtf(d2));
            f32 fade = 1.0f - d2 / 14400.0f;
            f32 power = step * fade * fade / (d2 + 9.0f);
            f32 right = fminf(1.0f, fmaxf(0.0f, 0.5f + 2.0f * dir.x));
            for (u32 side = 0; side < 2; side++) {
                u32 slot = (tube->upper ? 0 : 2) + side;
                f32 weight = power * (side ? right : 1.0f - right);
                accumulate(panel->verge[slot], dir, weight);
                accumulate(panel->rail_axis[slot], tangent, weight);
            }
        }
    }

    /* Fade out at the seventh nearest lamp so the six-slot budget cannot
     * cause a light to switch abruptly. Use the actual lens length. */
    f32 dist[7];
    const Lamp* nearest[7] = {0};
    for (u32 i = 0; i < 7; i++) dist[i] = 90.0f * 90.0f;
    for (u32 i = 0; i < s_count; i++) {
        const Lamp* lamp = &s_lamps[i];
        if (!(lamp->area_mask & g_bg_work.area_mask)) continue;
        Vec p;
        PSVECSubtract(&lamp->center, eye, &p);
        f32 d2 = PSVECDotProduct(&p, &p);
        if (d2 >= dist[6]) continue;
        u32 k = 6;
        while (k && d2 < dist[k - 1]) {
            dist[k] = dist[k - 1];
            nearest[k] = nearest[k - 1];
            k--;
        }
        dist[k] = d2;
        nearest[k] = lamp;
    }
    for (u32 i = 0; i < 6 && nearest[i]; i++) {
        const Lamp* lamp = nearest[i];
        Vec mid = {0}, p, length;
        for (u32 j = 0; j < 4; j++) mid = offset(mid, lamp->ring[3][j], 0.25f);
        PSVECSubtract(&mid, eye, &p);
        PSVECSubtract(&lamp->ring[3][2], &lamp->ring[3][1], &length);
        Vec dir = view_direction(view, p);
        f32 fade = 1.0f - dist[i] / fmaxf(0.01f, dist[6]);
        PSVECScale(&dir, &dir, 1.0f / fmaxf(0.01f, PSVECMag(&dir)));
        accumulate(panel->verge[4 + i], dir, PSVECMag(&length) * fade * fade / (dist[i] + 6.0f));
    }
}

static inline void vertex(const Vec* v, u32 color) {
    GXPosition3f32(v->x, v->y, v->z);
    GXColor1u32(color);
}

/* Matrix A and the GX position matrix already hold the view of static mesh 0. */
void cx_twist_geometry_draw(void) {
    u16 visible[MAX_LAMPS];
    BOOL distant[MAX_LAMPS];
    u16 rails[MAX_RAIL_TRIANGLES];
    u32 count = 0;
    u32 lamp_vertices = 0;
    u32 rail_count = 0;
    const f32* z = mathutil_scratch()->mtxa[2];
    for (u32 i = 0; i < s_count; i++) {
        if (!(s_lamps[i].area_mask & g_bg_work.area_mask)) continue;
        const Vec* p = &s_lamps[i].center;
        if (!view_frustum_test_sphere_display(p, 6.0f)) continue;
        /* When the housing's chamfers are subpixel, keep the four luminous
         * faces in the same batch so the row doesn't blink out on a crest. */
        f32 depth = -(p->x * z[0] + p->y * z[1] + p->z * z[2] + z[3]);
        distant[count] = depth > 390.0f;
        lamp_vertices += distant[count] ? 16 : VERTICES_PER_LAMP;
        visible[count++] = (u16)i;
    }
    for (u32 i = 0; i < s_rail_count; i++) {
        const RailFace* face = &s_rails[i];
        if (!(face->area_mask & g_bg_work.area_mask)) continue;
        if (view_frustum_test_sphere_display(&face->center, face->radius)) rails[rail_count++] = (u16)i;
    }
    if (!count && !rail_count) return;

    gxutil_set_vtx_desc_direct((1 << GX_VA_POS) | (1 << GX_VA_CLR0));
    gxutil_set_cull_mode(GX_CULL_NONE);
    gxutil_set_z_mode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    gxutil_set_blend_mode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    gxutil_enable_fog(TRUE);
    gxutil_set_num_chans(1);
    gxutil_set_chan_ctrl(GX_COLOR0A0, GX_FALSE, GX_SRC_VTX, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
    gxutil_set_num_tex_gens(0);
    gxutil_set_num_ind_stages(0);
    gxutil_set_num_tev_stages(1);
    gxutil_set_tev_direct(GX_TEVSTAGE0);
    gxutil_set_tev_order(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    gxutil_set_tev_op(GX_TEVSTAGE0, GX_PASSCLR);
    gxutil_set_tev_swap_mode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);

    if (rail_count) {
        GXBegin(GX_TRIANGLES, GX_VTXFMT0, (u16)(rail_count * 3));
        for (u32 i = 0; i < rail_count; i++) {
            const RailFace* face = &s_rails[rails[i]];
            for (u32 j = 0; j < 3; j++) vertex(&face->corners[j], face->colors[j]);
        }
    }
    if (!count) return;
    GXBegin(GX_QUADS, GX_VTXFMT0, (u16)lamp_vertices);
    for (u32 i = 0; i < count; i++) {
        const Lamp* lamp = &s_lamps[visible[i]];
        static const u32 lo[RINGS - 1] = {0x110F1AFF, 0x344163FF, 0xFFA024FF, 0xFF6908FF};
        static const u32 hi[RINGS - 1] = {0x30374CFF, 0xFF650AFF, 0xFFFFFFFF, 0x482235FF};
        for (u32 k = 0; k + 1 < RINGS; k++) {
            if (distant[i] && k != 2) continue;
            for (u32 j = 0; j < 4; j++) {
                u32 next = (j + 1) % 4;
                vertex(&lamp->ring[k][j], lo[k]);
                vertex(&lamp->ring[k][next], lo[k]);
                vertex(&lamp->ring[k + 1][next], hi[k]);
                vertex(&lamp->ring[k + 1][j], hi[k]);
            }
        }
        if (!distant[i]) {
            for (u32 j = 0; j < 4; j++) vertex(&lamp->ring[RINGS - 1][j], 0x202335FF);
        }
    }
}
