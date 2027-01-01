/* Mute City's galleries use additive glass over an empty shell. The CX material
 * shades the rooms as well as the reflections. Composite once, allowing the
 * normal GX fade to remain effective on the skybridges and station. */
#include "game.h"
#include "main/cx_city_geometry.h"
#include "main/background.h"
#include "main/cx_courses.h"
#include "main/screen_effect.h"

typedef struct CityMesh {
    GmaMesh* mesh;
    GmaMesh original;
    GmaMesh enhanced;
} CityMesh;

static CityMesh s_meshes[48];
static u32 s_count;
static BOOL s_enhanced;

static CityMesh* city_mesh(GmaMesh* mesh) {
    if (s_count >= ARRAY_COUNT(s_meshes)) return NULL;
    CityMesh* m = &s_meshes[s_count++];
    m->mesh = mesh;
    m->original = m->enhanced = *mesh;
    return m;
}

/* Spin a new facade around the communications tower's existing shaft. Its three
 * observation decks have to meet the original bridge, stays and antenna. Keep
 * the base and crown separate from the repeated 47 m section. */
typedef struct Ring {
    f32 y, radius;
} Ring;

typedef struct FacadeVertex {
    Vec pos, nrm;
    GXColor color;
    f32 uv[2], reflection[2];
} FacadeVertex;

enum { SIDES = 40, STRIP_VERTS = 2 * (SIDES + 1), STRIP_BYTES = 3 + STRIP_VERTS * sizeof(FacadeVertex) };
enum { FACADE_ATTRS = (1u << GX_VA_POS) | (1u << GX_VA_NRM) | (1u << GX_VA_CLR0) |
                      (1u << GX_VA_TEX0) | (1u << GX_VA_TEX1) };
_Static_assert(sizeof(FacadeVertex) == 44, "Float position, normal, RGBA8 and two UV pairs");
static u8 s_wall[70 * STRIP_BYTES];
static u8 s_windows[9 * STRIP_BYTES];

/* A native GX triangle strip in list 0, winding outwards. The shared shader
 * receives a separate UV belt for each storey and each bevel. */
static void facade_strip(GmaMesh* mesh, Ring lo, Ring hi, f32 center, f32 depth, f32 belt, f32 height,
                         f32 repeats) {
    u8* p = mesh->dl_data + mesh->dl_size[0];
    u16 count = STRIP_VERTS;
    *p++ = GX_TRIANGLESTRIP;
    memcpy(p, &count, sizeof(count));
    p += sizeof(count);
    f32 dr = hi.radius - lo.radius;
    f32 dy = hi.y - lo.y;
    for (u32 j = 0; j <= SIDES; j++) {
        f32 u = (f32)j / SIDES;
        f32 angle = j == SIDES ? 0.0f : u * 6.28318530718f;
        f32 x = cosf(angle), z = sinf(angle);
        f32 inv = 1.0f / sqrtf(dr * dr + dy * dy * (x * x + z * z / (depth * depth)));
        for (u32 k = 0; k < 2; k++) {
            Ring r = k ? hi : lo;
            FacadeVertex v = {
                {center + x * r.radius, r.y, z * r.radius * depth},
                {x * dy * inv, -dr * inv, z * dy * inv / depth},
                {191, 191, 191, 255},
                {repeats * u, k ? belt : belt + height},
                {u, (f32)(1 - k)},
            };
            memcpy(p, &v, sizeof(v));
            p += sizeof(v);
        }
    }
    mesh->dl_size[0] += STRIP_BYTES;
}

static void ring_strip(GmaMesh* mesh, Ring lo, Ring hi, u32 belt) {
    facade_strip(mesh, lo, hi, 0.0f, 1.0f, (f32)belt, 1.0f, 4.0f);
}

static void new_list(GmaMesh* mesh, u8* data) {
    mesh->vtx_attrs = FACADE_ATTRS;
    mesh->flags &= ~GMA_MESH_DOUBLE_SIDED;
    mesh->dl_flags = GMA_MESH_DL0;
    mesh->dl_data = data;
    mesh->dl_size[0] = mesh->dl_size[1] = 0;
}

static void tower(GmaModel* model, BOOL oval) {
    /* Sonic Oval uses the same dimensions, with one opaque glazing mesh for
     * all nine galleries. Check each native layout before swapping any lists. */
    if (model->opaque_mesh_count != (oval ? 5 : 9) || model->translucent_mesh_count != (oval ? 1 : 3) ||
        (model->flags & (GMA_MODEL_SKIN | GMA_MODEL_16BIT))) return;
    GmaMesh* meshes = gma_model_first_mesh(model);
    const u32 wall_index = oval ? 0 : 7;
    const u32 glass_index = oval ? 3 : 10;
    const u32 count = oval ? 2 : 3;
    if (s_count + count > ARRAY_COUNT(s_meshes)) return;
    for (u32 i = 0; i < count; i++) {
        const GmaMesh* m = &meshes[i ? glass_index + i - 1 : wall_index];
        u32 attrs = FACADE_ATTRS;
        if (oval) {
            attrs &= ~(1u << GX_VA_CLR0);
            if (i) attrs &= ~(1u << GX_VA_TEX1);
        }
        u16 slot = oval ? (i ? 122 : 121) : (i ? 6 : 16);
        if (m->vtx_attrs != attrs || m->tex_count != (oval && i ? 1 : 2) || m->tex_index[0] >= model->tex_count ||
            gma_model_textures(model)[m->tex_index[0]].tpl_index != slot) return;
    }
    GmaMesh* wall = &city_mesh(meshes + wall_index)->enhanced;
    GmaMesh* glass = &city_mesh(meshes + glass_index)->enhanced;
    GmaMesh* lower = glass;
    new_list(wall, s_wall);
    new_list(glass, s_windows);
    if (!oval) {
        lower = &city_mesh(meshes + 11)->enhanced;
        new_list(lower, s_windows + 8 * STRIP_BYTES);
        glass->blend = lower->blend = GX_BL_ONE;
    }
    /* The wider projecting lips cast a thin dark return on the recessed
     * glazing. The original metal uprights pass in front of the upper belt. */
    static const Ring base[] = {{-51.1f, 9.9f}, {-46.0f, 12.5f}, {-41.9f, 13.8f}, {-41.5f, 13.8f},
                                {-38.6f, 12.5f}, {-38.2f, 11.9f}};
    static const Ring deck[] = {
        {-38.2f, 11.9f}, {-33.2f, 10.7f}, {-32.8f, 11.4f}, {-32.5f, 11.6f}, {-32.1f, 11.6f},
        {-31.9f, 11.35f}, {-26.1f, 11.35f}, {-25.9f, 11.2f}, {-25.4f, 10.6f}, {-18.8f, 10.6f},
        {-18.2f, 11.45f}, {-17.9f, 11.45f}, {-17.6f, 11.3f}, {-11.7f, 11.3f}, {-11.3f, 11.1f},
        {-9.9f, 10.3f}, {-3.7f, 13.55f}, {-3.3f, 15.55f}, {-2.8f, 15.9f}, {-2.3f, 15.9f},
    };
    static const Ring collar[] = {{1.7f, 13.55f}, {4.7f, 13.55f}, {5.4f, 13.95f}, {6.1f, 13.95f},
                                  {8.4f, 13.1f}, {8.85f, 11.9f}};
    static const Ring cap[] = {{96.5f, 13.6f}, {97.0f, 12.25f}, {98.5f, 12.8f}, {99.2f, 12.75f}, {104.3f, 7.1f}};
    /* Three glass faces per module, two collars, a base and a crown. */
    _Static_assert(ARRAY_COUNT(base) - 1 + 3 * (ARRAY_COUNT(deck) - 4) + 2 * ARRAY_COUNT(collar) +
                       ARRAY_COUNT(cap) <= sizeof(s_wall) / STRIP_BYTES, "Tower wall storage");
    u32 skin = 0, level = 0;
    Ring prev = base[0];
    for (u32 i = 1; i < ARRAY_COUNT(base); i++) {
        ring_strip(wall, prev, base[i], skin++);
        prev = base[i];
    }
    for (u32 j = 0; j < 3; j++) {
        f32 offset = j * 47.05f;
        for (u32 i = 1; i < ARRAY_COUNT(deck); i++) {
            Ring next = {deck[i].y + offset, deck[i].radius};
            if (i == 1 || i == 9 || i == 16) {
                /* The two window sheets map 6x1 and 24x2 panes per UV tile.
                 * Keep the same 96 panes and two storeys around each ring. */
                if (oval) facade_strip(glass, prev, next, 0.0f, 1.0f, level * 2.0f, 2.0f, 16.0f);
                else ring_strip(level ? glass : lower, prev, next, level);
                level++;
            } else {
                ring_strip(wall, prev, next, skin++);
            }
            prev = next;
        }
        if (j == 2) break;
        for (u32 i = 0; i < ARRAY_COUNT(collar); i++) {
            Ring next = {collar[i].y + offset, collar[i].radius};
            ring_strip(wall, prev, next, skin++);
            prev = next;
        }
    }
    for (u32 i = 0; i < ARRAY_COUNT(cap); i++) {
        ring_strip(wall, prev, cap[i], skin++);
        prev = cap[i];
    }
}

/* The trio of tapered office towers has a single opaque base model and
 * transparent window decals. Replace the two shell meshes with continuous
 * elliptical walls, keeping the connecting galleries and their lighting. */
static void spires(GmaModel* model) {
    if (model->opaque_mesh_count != 5 || model->translucent_mesh_count != 6 ||
        (model->flags & (GMA_MODEL_SKIN | GMA_MODEL_16BIT)) || s_count + 2 > ARRAY_COUNT(s_meshes))
        return;
    GmaMesh* meshes = gma_model_first_mesh(model);
    const u32 indices[] = {2, 3, 6};
    const u32 layers[] = {103, 100, 98};
    for (u32 i = 0; i < ARRAY_COUNT(indices); i++) {
        const GmaMesh* m = &meshes[indices[i]];
        if (!m->tex_count || m->tex_index[0] >= model->tex_count ||
            gma_model_textures(model)[m->tex_index[0]].tpl_index != layers[i]) return;
    }

    static const Ring profile[] = {
        {122.3f, 21.0f}, {149.0f, 37.5f}, {154.7f, 39.5f}, {540.0f, 39.5f}, {544.0f, 40.2f},
        {548.0f, 39.8f}, {565.0f, 33.0f}, {577.0f, 26.0f}, {581.0f, 25.0f}, {610.0f, 22.0f},
        {614.0f, 21.5f}, {623.0f, 17.0f}, {630.0f, 10.0f}, {633.0f, 0.0f},
    };
    static u8 shell_data[3 * (ARRAY_COUNT(profile) - 3) * STRIP_BYTES];
    static u8 office_data[3 * 2 * STRIP_BYTES];
    GmaMesh* wall = &city_mesh(meshes + 2)->enhanced;
    GmaMesh* glass = &city_mesh(meshes + 3)->enhanced;
    new_list(wall, shell_data);
    new_list(glass, office_data);
    /* Use the glass texture as the first layer without the old decal mask.
     * The opaque walls now occlude the original decals behind the glazing. */
    glass->tex_index[0] = meshes[6].tex_index[0];
    glass->tex_count = 1;
    for (u32 j = 0; j < 3; j++) {
        f32 center = ((f32)j - 1.0f) * 129.6f;
        Ring prev = profile[0];
        if (j == 1) prev.y += 140.4f;
        for (u32 i = 1; i < ARRAY_COUNT(profile); i++) {
            Ring next = profile[i];
            if (j == 1 && i <= 2) next.y += 140.4f;
            if (i == 3 || i == 9) {
                f32 storeys = i == 9 ? 1.0f : (j == 1 ? 8.0f : 13.0f);
                f32 top = (f32)(j * 16 + (i == 9 ? 0 : 1));
                facade_strip(glass, prev, next, center, 1.52f, top, storeys, 4.0f);
            } else {
                facade_strip(wall, prev, next, center, 1.52f, (f32)i, 1.0f, 4.0f);
            }
            prev = next;
        }
    }
}

static void select_meshes(BOOL enhanced) {
    if (s_enhanced == enhanced) return;
    for (u32 i = 0; i < s_count; i++) {
        CityMesh* m = &s_meshes[i];
        *m->mesh = enhanced ? m->enhanced : m->original;
    }
    s_enhanced = enhanced;
}

void cx_city_geometry_free(void) {
    select_meshes(FALSE);
    s_count = 0;
}

void cx_city_geometry_update(void) {
    select_meshes(cx_mute_city_background(stage_get_course()) && GXPortTwistRoadEnabled());
}

void cx_city_geometry_prepare(void) {
    /* A race restart can reuse the same venue without calling bg_free. */
    cx_city_geometry_free();
    BOOL oval = g_bg_work.bg_id == 17;
    if ((!oval && g_bg_work.bg_id != 1) || !cx_mute_city_background(stage_get_course()) || !g_bg_gma) return;
    for (u32 i = 0; i < g_bg_gma->model_count; i++) {
        GmaModel* model = g_bg_gma->models[i].model;
        if (!model || !gma_model_is_native(model) || (model->flags & GMA_MODEL_EFFECTIVE)) continue;
        const char* name = g_bg_gma->models[i].name;
        if (name && strcmp(name, "TOWER01_A_LOD") == 0) {
            tower(model, oval);
            continue;
        }
        if (name && strcmp(name, "FARBIL02") == 0) {
            spires(model);
            continue;
        }
        GmaMesh* mesh = gma_model_first_mesh(model) + model->opaque_mesh_count;
        for (u32 j = 0; j < model->translucent_mesh_count; j++, mesh++) {
            if (!mesh->tex_count || mesh->tex_index[0] >= model->tex_count || mesh->blend != 0x14) continue;
            GmaTexture* tex = &gma_model_textures(model)[mesh->tex_index[0]];
            BOOL glass = oval ? (tex->tpl_index == 69 || (tex->tpl_index == 120 && !(tex->flags & GMA_TEX_TEV_SPECIAL)))
                              : tex->tpl_index == 6;
            if (!glass || !tex->tex_obj) continue;
            CityMesh* m = city_mesh(mesh);
            if (m) {
                m->enhanced.blend = (tex->flags & GMA_TEX_ALPHA_ONLY)
                    ? GX_BL_ONE : GX_BL_SRCALPHA | (GX_BL_INVSRCALPHA << 4);
            }
        }
    }
    cx_city_geometry_update();
}
