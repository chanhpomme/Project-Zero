#include "main/cx_venues.h"
#include "main/cx_courses.h"

/* Material codes shared with cx_venues.glsl. Stage and background use independent
 * TPL tables, even for models with the same name. Only tag a mesh's base layer.
 * Its other layers still drive reflection masks, scrolling light and opacity. */
static BOOL starts(const char* name, const char* prefix) {
    return strncmp(name, prefix, strlen(prefix)) == 0;
}

static u8 venue_material(s32 course, const char* name, u16 slot, BOOL stage) {
    switch (course) {
    case 5: case 21: case 31: /* Aeropolis */
        if (stage) {
            if (starts(name, "TOW_BUILDING") || starts(name, "TOW_BLDMRG") || starts(name, "TOW_FAR_") ||
                starts(name, "4DIV_BUILDING") || starts(name, "TOW_C31_") || starts(name, "FAR_BILD")) {
                if (strstr(name, "BOTTOM") || (course == 21 && slot == 136)) return GX_PORT_CIRCUIT_METAL;
                return GX_PORT_CIRCUIT_FACADE;
            }
            if (starts(name, "TUNNEL") || starts(name, "TONNEL") || starts(name, "TOW_CAR_TOWER") ||
                starts(name, "ROBO") || starts(name, "station_aircar")) return GX_PORT_CIRCUIT_METAL;
        } else {
            if (starts(name, "TOW_SKY")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "MAIN_COMP_WIN") || starts(name, "WINDOW")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "TOW_CAR_TOWER") && (slot == 97 || slot == 119 || slot == 129)) return GX_PORT_CIRCUIT_FACADE;
            if (starts(name, "TOW_CAR_") || starts(name, "TOW_PASSAGE") || starts(name, "BUILDING_PLANT") ||
                starts(name, "MAIN_COMP") || starts(name, "GPOLE") || starts(name, "PISTON") ||
                strstr(name, "MECHA")) return GX_PORT_CIRCUIT_METAL;
        }
        break;

    case 7: case 13: case 33: /* Port Town */
        if (stage) {
            if (starts(name, "SHIP_BAY") || starts(name, "C_TOWER") || starts(name, "CGATE") ||
                starts(name, "DYNAMO")) return GX_PORT_CIRCUIT_METAL;
            if (starts(name, "AERIAL_BEACON") || starts(name, "HOLOGATE")) return GX_PORT_CIRCUIT_LIGHT;
        } else {
            if (strstr(name, "SKY_DOME")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "POR_GROUND")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "GROUNDLIGHTS") || starts(name, "LR_SIGNAL")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "OFFICE") || starts(name, "HOTEL") || starts(name, "WAREHOUSE") ||
                starts(name, "SHIP_STATION") || starts(name, "AIRDOCK")) {
                if (slot == 25 || slot == 26 || slot == 39) return GX_PORT_CIRCUIT_FACADE;
                if (slot == 40 || slot == 98 || slot == 96) return GX_PORT_CIRCUIT_LIGHT;
                return GX_PORT_CIRCUIT_METAL;
            }
            if (strstr(name, "_SHAFT") || starts(name, "DOME_BASE") || starts(name, "TOP_TERMINAL") ||
                starts(name, "CATAPALT") || starts(name, "ROBO")) return GX_PORT_CIRCUIT_METAL;
        }
        break;

    case 8: case 9: case 34: /* Lightning */
        if (stage) {
            if (starts(name, "LIG_GUIDELING") || starts(name, "LIG_BEAMLIGHT")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "LIG_")) {
                /* The same blue and amber engine lights occupy different slots. */
                if ((course == 8 && (slot == 146 || slot == 165 || slot == 198)) ||
                    (course == 9 && (slot == 178 || slot == 186 || slot == 202)) ||
                    (course == 34 && (slot == 34 || slot == 35 || slot == 124))) return GX_PORT_CIRCUIT_LIGHT;
                return GX_PORT_CIRCUIT_METAL;
            }
        } else if (starts(name, "LIG_GROUND")) {
            return slot == 157 || slot == 160 || slot == 152 ? GX_PORT_CIRCUIT_LIGHT : GX_PORT_CIRCUIT_SKY;
        }
        break;

    case 10: case 11: case 35: /* Green Plant. The trees, ground and sky are stage objects. */
        if (!stage) break;
        if (starts(name, "FOR_SKY") || starts(name, "FOR_GROUND02")) return GX_PORT_CIRCUIT_SKY;
        if (starts(name, "FOR_GROUND")) {
            if (course == 35 && (slot == 147 || slot == 154 || slot == 174)) return GX_PORT_CIRCUIT_SKY;
            if (course == 35 && (slot == 178 || slot == 139)) return GX_PORT_CIRCUIT_FACADE;
            return GX_PORT_CIRCUIT_TERRAIN;
        }
        if (starts(name, "N_TREE") || starts(name, "N_LEAVE") || starts(name, "FOR_LEAV") ||
            starts(name, "FOR_LAB_LEAVE") || starts(name, "FOR_TREE") || starts(name, "FOR_LOWTREE") ||
            starts(name, "CLASH_TREE")) return GX_PORT_CIRCUIT_TERRAIN;
        if (starts(name, "FOR_OUTP_SPLA") || starts(name, "FOR_FALLLIGHT")) return GX_PORT_CIRCUIT_LIGHT;
        if (starts(name, "FOR_PLANT") || starts(name, "FOR_2PLANT") || starts(name, "FOR_TOWER") ||
            starts(name, "FOR_OUTP_") || starts(name, "FOR_BROCK") || starts(name, "FOR_GATPARTS")) return GX_PORT_CIRCUIT_METAL;
        break;

    case 14: case 27: /* Big Blue */
        if (stage) {
            if (starts(name, "OCE_OCEAN") || starts(name, "OCE_UMI") || strstr(name, "CASCADE")) return GX_PORT_CIRCUIT_WATER;
            if (starts(name, "OCE_DOMICILE")) return GX_PORT_CIRCUIT_FACADE;
            if (starts(name, "OCE_TER_RED_LAMP")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "CUBE") || starts(name, "OCE_")) return GX_PORT_CIRCUIT_METAL;
        } else {
            if (starts(name, "OCE_OCESKY")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "OCE_POOL")) return GX_PORT_CIRCUIT_WATER;
            if (starts(name, "OCE_HOTEL_YASI")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "OCE_HOTEL") || starts(name, "OCE_BUILDING")) return GX_PORT_CIRCUIT_FACADE;
            if (starts(name, "HIWAY_") || starts(name, "OCE_SHIP") || starts(name, "OCE_GONDORA")) return GX_PORT_CIRCUIT_METAL;
        }
        break;

    case 15: case 17: /* Fire Field */
        if (stage) {
            if (starts(name, "FIR_SKY")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "FIR_GROCK") || starts(name, "FIR_SIDEROCK")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "FIR_STAND") || starts(name, "FIR_TOWER")) return GX_PORT_CIRCUIT_METAL;
        } else if (starts(name, "FIR_")) {
            if (strstr(name, "FIRE") || starts(name, "FIR_METIO") || starts(name, "FIR_PROM") ||
                starts(name, "FIR_CROSS")) return GX_PORT_CIRCUIT_LIGHT;
            return GX_PORT_CIRCUIT_METAL;
        }
        break;

    case 16: case 29: /* Casino Palace */
        if (stage) {
            if (starts(name, "SIGNRING") || starts(name, "SLOT_REEL")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "SLOT") || starts(name, "DOOR_")) return GX_PORT_CIRCUIT_METAL;
        } else {
            if (starts(name, "CAS_SKY")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "STATUE")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "VISION") || starts(name, "LRSIGN") || starts(name, "TOTAL_BET") ||
                starts(name, "JUKEBOX") || starts(name, "CHANDELIER")) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "ROULETTE") || starts(name, "CHIPBLDG") || starts(name, "FLOOR")) {
                if (slot == 52 || slot == 75 || slot == 85 || slot == 120) return GX_PORT_CIRCUIT_LIGHT;
                return GX_PORT_CIRCUIT_METAL;
            }
        }
        break;

    case 24: /* Cosmo Terminal */
        if (stage) break;
        if (starts(name, "ELV_JUPITER") || starts(name, "ELV_STARS")) return GX_PORT_CIRCUIT_SKY;
        if (starts(name, "ELV_SCREEN") || starts(name, "ELV_INFO") || starts(name, "ELV_BOX_LT") ||
            starts(name, "ELV_STARRING") || starts(name, "ELV_SUNRISE")) return GX_PORT_CIRCUIT_LIGHT;
        if (starts(name, "ELV_COLONY")) return GX_PORT_CIRCUIT_FACADE;
        if (starts(name, "ELV_TOWER") || starts(name, "ELV_CARGO") || starts(name, "ELV_TOP") ||
            starts(name, "ELV_BOX") || starts(name, "SPACE_PLANE")) return GX_PORT_CIRCUIT_METAL;
        break;

    case 25: case 26: /* Sand Ocean */
        if (stage) {
            if (starts(name, "SAN_GROUND")) {
                if (slot == (course == 25 ? 106 : 94)) return GX_PORT_CIRCUIT_TERRAIN;
                return GX_PORT_CIRCUIT_SKY;
            }
            if (starts(name, "SAN_ROCK") || starts(name, "COBRA_SAND") || starts(name, "SEKIZO")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "SAN_PYRA_CRYSTAL") ||
                (starts(name, "SAN_C2") && slot == (course == 25 ? 71 : 66))) return GX_PORT_CIRCUIT_LIGHT;
            if (starts(name, "SAN_PYRA") || starts(name, "SAN_C2") || starts(name, "SAN_TUN") ||
                starts(name, "SAND_TUN") || starts(name, "SAN_IN_") || starts(name, "SAN_OUTWALL") ||
                starts(name, "SAN_BIG_GATE") || starts(name, "SAN_SINP") || starts(name, "BIG_SINP") ||
                starts(name, "KING_SHIP")) return GX_PORT_CIRCUIT_METAL;
        } else {
            if (slot == 10 && (starts(name, "FAR_ROCK") || starts(name, "SAN_"))) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "SAN_BIGTOWN") || starts(name, "SAN_ROKA") || starts(name, "SOLAR_")) return GX_PORT_CIRCUIT_METAL;
        }
        break;

    case 28: /* Phantom Road. Retain the additive colour of the scrolling cube faces. */
        if (stage) {
            if (starts(name, "C28_BLOCK")) return GX_PORT_CIRCUIT_WATER;
        } else {
            if (strstr(name, "SPHERE")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "CUBE01") || starts(name, "WALL01") || strstr(name, "GROUND_PLANE")) return GX_PORT_CIRCUIT_WATER;
            if (starts(name, "GRID_BEAM")) return GX_PORT_CIRCUIT_LIGHT;
        }
        break;

    case 32: /* Outer Space */
        if (stage) {
            if (starts(name, "MET_ROCKET")) return GX_PORT_CIRCUIT_METAL;
        } else {
            if (starts(name, "MET_SKY") || starts(name, "MET_GROUND") || starts(name, "MET_BIGCLOUD")) return GX_PORT_CIRCUIT_SKY;
            if (starts(name, "MET_AST") || starts(name, "MET_METEOR")) return GX_PORT_CIRCUIT_TERRAIN;
            if (starts(name, "MET_SOLPANEL") || starts(name, "SAT_WING")) return GX_PORT_CIRCUIT_FACADE;
            if (starts(name, "MET_CATAPALT") || starts(name, "MET_POLE") || starts(name, "MET_RO") ||
                starts(name, "SATELLITE")) return GX_PORT_CIRCUIT_METAL;
        }
        break;
    }
    return 0;
}

static void tag_archive(s32 course, Gma* archive, BOOL stage) {
    if (!archive) return;
    for (u32 i = 0; i < archive->model_count; i++) {
        const char* name = archive->models[i].name;
        GmaModel* model = archive->models[i].model;
        if (!name || !model || !gma_model_is_native(model) || (model->flags & GMA_MODEL_EFFECTIVE)) continue;
        const GmaMesh* meshes = gma_model_first_mesh(model);
        const GmaTexture* layers = gma_model_textures(model);
        u32 count = model->opaque_mesh_count + model->translucent_mesh_count;
        for (u32 j = 0; j < count; j++) {
            const GmaMesh* mesh = &meshes[j];
            if (!mesh->tex_count || mesh->tex_index[0] >= model->tex_count) continue;
            const GmaTexture* layer = &layers[mesh->tex_index[0]];
            if (!layer->tex_obj || (layer->flags & (GMA_TEX_TEV_SPECIAL | GMA_TEX_DEFERRED))) continue;
            u8 kind = venue_material(course, name, layer->tpl_index, stage);
            /* bg_load can retain the venue for a story stage or a different course.
             * Stage tracks have their own tags, so leave unrecognised stage models alone. */
            if (kind || !stage) GXPortSetCircuitMaterial(layer->tex_obj, kind, kind ? (u8)course : 0);
        }
    }
}

void cx_venues_prepare(s32 course, Gma* bg, Gma* stage) {
    if (cx_course_mute_city(course)) return;
    tag_archive(course, bg, FALSE);
    if (cx_course_other(course)) tag_archive(course, stage, TRUE);
}
