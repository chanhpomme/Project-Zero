/* Render-only running lights on static circuit hardware. A light lives
 * entirely on one authored strip. No connections across jumps or branches. */
#include "game.h"
#include "main/cx_verges.h"
#include "main/background.h"
#include "main/font.h"
#include "main/stcoli.h"
#include "dol/avload.h"
#include "dol/gxutil.h"

typedef struct Mount {
    u16 slot, shoulder;
    f32 min_width, max_width;
    f32 uv_width;
    u32 lens;
} Mount;

/* Measurements from the static LOD 0 meshes. Positive UV widths run across U,
 * negative across V. Where a vertical skirt shares the sill material and width,
 * require a common edge with the specified shoulder. Pipe and cylinder courses
 * only get lamps on the conventional sections at the start/finish. */
static const Mount s_mounts[] = {
    [5]  = { 44, 42, 0.92f, 4.00f,  1.00f, 0x28AFFFFF}, /* Aeropolis */
    [7]  = {  8,  0, 1.55f, 1.65f,  1.00f, 0xFFBD55FF}, /* Port Town */
    [8]  = {135,  0, 1.50f, 1.70f, -0.38f, 0xFFAE20FF}, /* Lightning */
    [9]  = { 69,  0, 1.10f, 2.60f,  0.00f, 0xFFAE20FF}, /* Half Pipe lip */
    [10] = { 26, 25, 1.40f, 3.00f,  1.00f, 0x35CAFFFF}, /* Green Plant */
    [11] = {228,  0, 1.55f, 1.65f,  1.00f, 0x54FFBEFF},
    [13] = { 13,  0, 1.55f, 1.65f,  1.00f, 0xFFBD55FF},
    [14] = { 58, 57, 1.40f, 1.60f,  1.00f, 0x39F2E6FF}, /* Big Blue */
    [15] = {156,  0, 2.90f, 3.10f, -1.00f, 0xFF6822FF}, /* Fire Field */
    [16] = {  3,  0, 4.15f, 4.35f, -1.00f, 0xFF4568FF}, /* Casino Palace */
    [17] = { 91,  0, 1.50f, 1.70f, -0.39f, 0xFF6822FF},
    [21] = {123, 29, 1.00f, 4.00f,  1.00f, 0x28AFFFFF},
    [24] = { 46, 42, 1.55f, 1.65f,  1.00f, 0xFFAD2CFF}, /* Cosmo Terminal */
    [25] = { 99, 98, 1.40f, 3.00f,  1.00f, 0x9284FFFF}, /* Sand Ocean */
    [26] = { 89, 85, 1.70f, 2.70f,  1.00f, 0x9284FFFF},
    [27] = { 98, 97, 1.40f, 1.60f,  1.00f, 0x39F2E6FF},
    [28] = { 10,  0, 4.15f, 4.35f,  1.00f, 0x69DCFFFF}, /* Phantom Road */
    [29] = { 10,  0, 4.15f, 4.35f, -1.00f, 0xFFD03CFF},
    [31] = { 42, 40, 1.40f, 1.60f,  1.00f, 0x28AFFFFF},
    [32] = { 80,  0, 5.05f, 5.25f,  1.00f, 0xFF8138FF}, /* Outer Space */
    [33] = { 48,  0, 1.55f, 1.65f,  1.00f, 0xFFBD55FF},
    [34] = { 90,  0, 1.45f, 2.75f, -0.39f, 0xFFAE20FF},
    [35] = { 97,  0, 1.95f, 2.75f,  1.00f, 0x54FFBEFF},
    [37] = { 11, 10, 1.30f, 1.70f,  1.00f, 0xFFB63FFF}, /* Training course */
    [38] = { 10,  0, 2.90f, 3.10f,  1.00f, 0x8EDBFFFF}, /* Canyon shoulder */
    [39] = {  5,  0, 4.15f, 5.30f, -1.00f, 0xFFD04BFF}, /* Casino Palace */
    [40] = {  5,  0, 4.00f, 4.30f,  1.00f, 0xFF8A32FF}, /* Convoy highway */
    [41] = {118,  0, 5.30f, 5.60f,  0.18f, 0xFFA136FF}, /* Reactor tunnel */
    [42] = {  6,  0, 1.95f, 2.05f, -1.00f, 0xFFAE3DFF}, /* Highway rail cap */
    [43] = {  3,  2, 0.45f, 1.70f,  1.00f, 0xFFB735FF}, /* Grand Prix */
    [44] = { 16,  0, 1.45f, 1.60f, -1.0f / 6, 0xFF6026FF}, /* Fire Field */
    [45] = {  3,  0, 0.00f, 0.00f,  0.00f, 0x74DFFFFF}, /* Open glass edges */
};

typedef struct Marker {
    Vec center;
    u32 group;
    Vec ring[4][4];
} Marker;

/* Multiplex has up to four instances in the same position, each for a
 * different combination of draw areas and screen counts. */
typedef struct Placement {
    u32 object[4], count;
} Placement;

static Placement s_groups[64];
static u32 s_groups_used;

enum { MARKERS = 4096, BATCH = 1024, NEAR_VERTS = 52, FAR_VERTS = 20 };
_Static_assert(BATCH * NEAR_VERTS <= 65535, "GXBegin takes a 16-bit vertex count");
static Marker s_markers[MARKERS];
static u32 s_count, s_lens;
/* The largest individual shoulder mesh group (Trident) has 1,959 vertices. */
static Vec s_shoulder[2048];
static u32 s_points;

static Vec add(Vec a, Vec b, f32 scale) {
    return (Vec){a.x + b.x * scale, a.y + b.y * scale, a.z + b.z * scale};
}

static Vec position(const u8* p) {
    Vec v;
    memcpy(&v, p, sizeof(v));
    return v;
}

typedef struct Edge {
    Vec center, across, normal;
} Edge;

static BOOL edge(const u8* v, u32 stride, u32 uv, s32 course, Edge* out) {
    const Mount* mount = &s_mounts[course];
    Vec a = position(v), b = position(v + stride);
    PSVECSubtract(&b, &a, &out->across);
    f32 width = PSVECMag(&out->across);
    if (!(width >= mount->min_width && width <= mount->max_width)) return FALSE;
    f32 t[2], u[2];
    memcpy(t, v + uv, sizeof(t));
    memcpy(u, v + stride + uv, sizeof(u));
    f32 du = fabsf(t[0] - u[0]), dv = fabsf(t[1] - u[1]);
    /* Allow longitudinal UV skew on the canyon bends and the mitered
     * Casino Palace corners. The transverse UV span stays one full tile. */
    if (fabsf(du - fmaxf(0, mount->uv_width)) > (course == 39 ? 0.37f : 0.08f) ||
        fabsf(dv - fmaxf(0, -mount->uv_width)) > (course == 38 ? 0.16f : 0.08f)) return FALSE;
    /* The reactor tube runs straight down local Z. Use one matching facet
     * on each wall above the floor, leaving the central lane and roof clear.
     * Fire Field wraps V around a six-sided rail. Use its inner bevel only. */
    if (course == 41 && (a.y < -16.0f || a.y > -10.0f || b.y < -16.0f || b.y > -10.0f)) return FALSE;
    if (course == 44 && fabsf(t[1] + u[1] - 5.0f / 6.0f) > 0.05f) return FALSE;
    if (mount->shoulder) {
        u32 i;
        for (i = 0; i < s_points; i++) {
            Vec d;
            PSVECSubtract(&s_shoulder[i], &a, &d);
            if (PSVECDotProduct(&d, &d) < 0.0004f) break;
            PSVECSubtract(&s_shoulder[i], &b, &d);
            if (PSVECDotProduct(&d, &d) < 0.0004f) break;
        }
        if (i == s_points) return FALSE;
    }
    out->center = add(a, out->across, 0.5f);
    out->normal = position(v + sizeof(Vec));
    return TRUE;
}

static void populate(Edge a, Edge b, u32 owner, f32 height) {
    Vec along, delta;
    PSVECSubtract(&b.center, &a.center, &along);
    PSVECSubtract(&b.across, &a.across, &delta);
    f32 length = PSVECMag(&along);
    if (!(length >= 7.0f && length <= 850.0f) || PSVECDotProduct(&a.across, &b.across) <= 0.0f) return;
    PSVECNormalize(&along, &along);
    u32 n = (u32)fmaxf(1.0f, floorf(length / 32.0f + 0.5f));
    f32 step = length / n;
    f32 extent = fminf(4.0f, step * 0.17f);
    const Mtx* mtx = g_coli_course->objects[owner].mtx;
    for (u32 j = 0; j < n && s_count < MARKERS; j++) {
        Vec across = add(a.across, delta, (j + 0.5f) / n), up;
        f32 width = fminf(0.84f, PSVECMag(&across) * 0.42f);
        PSVECNormalize(&across, &across);
        if (fabsf(PSVECDotProduct(&across, &along)) > 0.42f) continue;
        PSVECCrossProduct(&along, &across, &up);
        PSVECNormalize(&up, &up);
        f32 facing = PSVECDotProduct(&up, &a.normal);
        if (fabsf(facing) < 0.76f || facing * PSVECDotProduct(&up, &b.normal) < 0.50f) continue;
        if (facing < 0.0f) PSVECScale(&up, &up, -1.0f);
        Marker* m = &s_markers[s_count++];
        m->group = s_groups_used;
        Vec center = add(a.center, along, step * (j + 0.5f));
        PSMTXMultVec(*mtx, &center, &m->center);
        /* Recessed shoe, steel bevel and a tapered glass diffuser. Transform
         * once at load time, including the rotated instances on Aero Dive. */
        static const f32 h[] = {-0.12f, 0.08f, 0.16f, 0.54f};
        static const f32 radius[] = {1.0f, 1.0f, 0.89f, 0.68f};
        static const f32 reach[] = {1.0f, 1.0f, 0.83f, 0.69f};
        for (u32 k = 0; k < 4; k++) {
            Vec p = add(center, up, h[k] * height);
            for (u32 corner = 0; corner < 4; corner++) {
                Vec q = add(p, along, (corner < 2 ? -extent : extent) * reach[k]);
                q = add(q, across, (corner == 1 || corner == 2 ? width : -width) * radius[k]);
                PSMTXMultVec(*mtx, &q, &m->ring[k][corner]);
            }
        }
    }
}

/* Chapter 9 has no kerb. Each triangle spans the entire ribbon, with its
 * two equal-U vertices on one open edge. Inset a low glass stud into that
 * triangle, a metre from the drop, independent of the scrolling textures. */
static void glass_edge(const u8* v, u32 stride, u32 uv, u32 owner) {
    f32 u[3];
    for (u32 i = 0; i < 3; i++) memcpy(&u[i], v + i * stride + uv, sizeof(f32));
    u32 i;
    for (i = 0; i < 3; i++) {
        if (u[i] == u[(i + 1) % 3] && fabsf(u[i] - u[(i + 2) % 3]) == 1.0f) break;
    }
    if (i == 3) return;
    const u8* p = v + i * stride;
    const u8* q = v + (i + 1) % 3 * stride;
    const u8* r = v + (i + 2) % 3 * stride;
    Vec a = position(p), b = position(q), c = position(r);
    Vec along, inward;
    PSVECSubtract(&b, &a, &along);
    PSVECSubtract(&c, &a, &inward);
    if (PSVECDotProduct(&along, &along) < 49.0f) return;
    PSVECNormalize(&along, &along);
    inward = add(inward, along, -PSVECDotProduct(&inward, &along));
    if (PSVECDotProduct(&inward, &inward) < 1.0f) return;
    PSVECNormalize(&inward, &inward);
    Vec across;
    PSVECScale(&inward, &across, 2.0f);
    Edge start = {add(a, inward, 1.0f), across, position(p + sizeof(Vec))};
    Edge end = {add(b, inward, 1.0f), across, position(q + sizeof(Vec))};
    populate(start, end, owner, 0.32f);
}

/* Native display lists contain unaligned direct vertex records. Only consume
 * complete pairs on triangle strips and never carry an edge across a restart. */
static void read_mesh(GmaMesh* mesh, u32 owner, s32 course, BOOL shoulder) {
    u32 attrs = mesh->vtx_attrs;
    u32 uv = 24;
    if (attrs & (1u << GX_VA_NBT)) {
        uv += 24;
        attrs = (attrs & ~(1u << GX_VA_NBT)) | (1u << GX_VA_NRM);
    }
    if (attrs & (1u << GX_VA_CLR0)) {
        uv += 4;
        attrs &= ~(1u << GX_VA_CLR0);
    }
    u32 stride = uv + 8;
    if (attrs & (1u << GX_VA_TEX1)) stride += 8;
    if (attrs & (1u << GX_VA_TEX2)) stride += 8;
    attrs &= ~((1u << GX_VA_TEX1) | (1u << GX_VA_TEX2));
    if (attrs != ((1u << GX_VA_POS) | (1u << GX_VA_NRM) | (1u << GX_VA_TEX0)) || !mesh->dl_data) return;
    const u8* p = gma_mesh_display_lists(mesh);
    const u8* end = p + mesh->dl_size[0] + mesh->dl_size[1];
    while (p < end) {
        u8 command = *p++;
        if (!command) continue;
        if (end - p < 2 || command != GX_TRIANGLESTRIP) return;
        u16 count;
        memcpy(&count, p, sizeof(count));
        p += 2;
        if (count * stride > (size_t)(end - p)) return;
        Edge last;
        BOOL linked = FALSE;
        for (u32 j = 0; j < count; j++) {
            const u8* v = p + j * stride;
            if (shoulder) {
                if (s_points < ARRAY_COUNT(s_shoulder)) s_shoulder[s_points++] = position(v);
            } else if (course == 45) {
                if (j + 2 < count) glass_edge(v, stride, uv, owner);
            } else if (j + 1 < count) {
                Edge next;
                if (!edge(v, stride, uv, course, &next)) {
                    linked = FALSE;
                    continue;
                }
                if (linked) populate(last, next, owner, 1.0f);
                last = next;
                linked = TRUE;
                j++;
            }
        }
        p += count * stride;
    }
}

static BOOL same_placement(const ColiObject* a, const ColiObject* b) {
    if (a->tmpl->lods[0].model != b->tmpl->lods[0].model) return FALSE;
    /* Double Branches has duplicate transforms differing by a few microns. */
    for (u32 row = 0; row < 3; row++) {
        for (u32 col = 0; col < 4; col++) {
            if (fabsf((*a->mtx)[row][col] - (*b->mtx)[row][col]) > 0.00001f) return FALSE;
        }
    }
    return TRUE;
}

void cx_verges_prepare(s32 course) {
    s_count = 0;
    s_groups_used = 0;
    if (!g_coli_course || (u32)course >= ARRAY_COUNT(s_mounts)) return;
    const Mount* mount = &s_mounts[course];
    if (!mount->slot) return;
    s_lens = mount->lens;
    const char prefix[] = {'C', '0' + course / 10, '0' + course % 10, '_', 0};
    for (s32 i = 0; i < g_coli_course->object_count; i++) {
        const ColiObject* obj = &g_coli_course->objects[i];
        const ColiObjectTemplate* tmpl = obj->tmpl;
        if (!tmpl || !tmpl->lod_count || !tmpl->lods || !obj->mtx || obj->anim || obj->skeleton ||
            (obj->flags & (0x100000u | 0x300u))) continue; /* sway or billboard */
        const char* name = tmpl->lods[0].name;
        if (!name || strncmp(name, prefix, 4)) continue;
        if (course == 16 || course == 28 || course == 29 || course == 39 || course == 42 || course == 44) {
            /* The sloping inner panel or cap of the actual guardrail. */
            if (strncmp(name + 4, "GUARDRAIL", 9)) continue;
        } else if (strncmp(name + 4, "ROAD", 4) && strncmp(name + 4, "RAINROAD", 8)) {
            continue;
        }
        GmaModel* model = tmpl->lods[0].model;
        if (!model || !gma_model_is_native(model) ||
            (model->flags & (GMA_MODEL_EFFECTIVE | GMA_MODEL_SKIN | GMA_MODEL_16BIT))) continue;
        u32 group;
        for (group = 0; group < s_groups_used; group++) {
            Placement* other = &s_groups[group];
            if (other->count < ARRAY_COUNT(other->object) &&
                same_placement(obj, &g_coli_course->objects[other->object[0]])) {
                other->object[other->count++] = i;
                break;
            }
        }
        if (group < s_groups_used || group == ARRAY_COUNT(s_groups)) continue;
        u32 first = s_count;
        s_points = 0;
        for (u32 pass = mount->shoulder ? 0 : 1; pass < 2; pass++) {
            u32 meshes = model->opaque_mesh_count;
            if (course == 28 || course == 41 || course == 45) meshes += model->translucent_mesh_count;
            GmaMesh* mesh = gma_model_first_mesh(model);
            for (u32 j = 0; j < meshes; j++, mesh = gma_mesh_next(mesh)) {
                if (!mesh->tex_count || mesh->tex_index[0] >= model->tex_count) continue;
                const GmaTexture* tex = &gma_model_textures(model)[mesh->tex_index[0]];
                /* The same tube cross-section alternates between opaque
                 * sleeves (118) and translucent spans (116). */
                if (tex->flags & GMA_TEX_DEFERRED) continue;
                if (tex->tpl_index == (pass ? mount->slot : mount->shoulder) || (course == 41 && tex->tpl_index == 116))
                    read_mesh(mesh, i, course, !pass);
            }
        }
        if (s_count > first) s_groups[s_groups_used++] = (Placement){{i}, 1};
    }
}

static void vertex(const Vec* p, u32 color) {
    GXPosition3f32(p->x, p->y, p->z);
    GXColor1u32(color);
}

static void draw_batch(const u16* indices, const BOOL* near, u32 count, u16 vertices) {
    const u32 lo[] = {0x060B13FF, 0x8795ACFF, s_lens};
    const u32 hi[] = {0x364052FF, 0x192030FF, 0xFFFFFFFF};
    GXBegin(GX_QUADS, GX_VTXFMT0, vertices);
    for (u32 i = 0; i < count; i++) {
        const Marker* marker = &s_markers[indices[i]];
        for (u32 k = near[i] ? 0 : 2; k < 3; k++) {
            for (u32 j = 0; j < 4; j++) {
                u32 next = (j + 1) & 3;
                vertex(&marker->ring[k][j], lo[k]);
                vertex(&marker->ring[k][next], lo[k]);
                vertex(&marker->ring[k + 1][next], hi[k]);
                vertex(&marker->ring[k + 1][j], hi[k]);
            }
        }
        for (u32 j = 0; j < 4; j++) vertex(&marker->ring[3][j], s_lens);
    }
}

void cx_verges_draw(void) {
    if (!s_count || !g_coli_course) return;
    const f32* z = mathutil_scratch()->mtxa[2];
    u16 indices[BATCH];
    BOOL near[BATCH];
    u32 count = 0, vertices = 0;
    BOOL started = FALSE;
    BOOL visible[ARRAY_COUNT(s_groups)] = {0};
    for (u32 i = 0; i < s_groups_used; i++) {
        const Placement* group = &s_groups[i];
        for (u32 j = 0; j < group->count; j++) {
            if (group->object[j] >= (u32)g_coli_course->object_count) continue;
            /* Same enabled, screen and area checks as bg_objects_draw. */
            const ColiObject* obj = &g_coli_course->objects[group->object[j]];
            if ((obj->flags & 0x80800000u) != 0x800000u || !(obj->area_mask & g_bg_work.area_mask)) continue;
            if ((obj->flags & 0xE0) && !(obj->flags & g_bg_work.player_mask)) continue;
            visible[i] = TRUE;
            break;
        }
    }
    for (u32 i = 0; i < s_count; i++) {
        const Marker* m = &s_markers[i];
        if (!visible[m->group]) continue;
        const Vec* p = &m->center;
        if (!view_frustum_test_sphere_display(p, 4.5f)) continue;
        if (!started) {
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
            started = TRUE;
        }
        f32 depth = -(p->x * z[0] + p->y * z[1] + p->z * z[2] + z[3]);
        near[count] = depth < 350.0f;
        vertices += near[count] ? NEAR_VERTS : FAR_VERTS;
        indices[count++] = (u16)i;
        if (count == BATCH) {
            draw_batch(indices, near, count, (u16)vertices);
            count = vertices = 0;
        }
    }
    if (count) draw_batch(indices, near, count, (u16)vertices);
}
