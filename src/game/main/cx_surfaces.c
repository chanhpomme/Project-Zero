/* The same TPL number can mean a deck in one archive and an obstacle in
 * another. Select the course, model family and first texture layer together.
 * The original GX stages still supply the surface colour and opacity. */
#include "game.h"
#include "main/cx_courses.h"
#include "main/cx_surfaces.h"

typedef struct CircuitSurfaces {
    u16 deck[5];
    u16 grate[4];
    u16 trim[8];
    u16 rail[4];
    u16 charge;
} CircuitSurfaces;

/* First-layer TPL slots in stNN.gma. Zero is unused in these lists.
 * In the casino archives the additive ROAD surface is the driving
 * plane. The open steel structure below it uses separate STEEL models. */
static const CircuitSurfaces s_circuits[] = {
    /*       deck                 grate            trim                             lights        recharge */
    [5]  = {{74, 116},            {39},            {41, 42, 44},                    {36},         22},
    [7]  = {{75},                 {0},             {8, 10, 17, 27},                 {0},          20},
    [8]  = {{111, 138},           {0},             {17, 135, 139, 176},             {84, 140},    27},
    [9]  = {{157},                {159},           {66, 67, 68, 69, 190},           {36, 59},     38},
    [10] = {{23, 24, 29, 30, 31}, {34, 136, 193},  {25, 26},                        {27, 165},    5},
    [11] = {{213, 215},           {195},           {212, 222, 228, 230},            {27},         29},
    [13] = {{81},                 {0},             {11, 12, 13, 15, 30},            {0},          27},
    [14] = {{31, 53, 54},         {0},             {11, 34, 35, 36, 38, 57, 58},    {41},         6},
    [15] = {{136, 198},           {0},             {20, 156, 196, 197},             {0},          16},
    [16] = {{0},                  {19},            {3},                             {0},          43},
    [17] = {{25, 110},            {130},           {28, 91, 93, 94},                {0},          5},
    [21] = {{53, 141},            {52},            {29, 122, 123},                  {120},        146},
    [24] = {{37, 39, 40, 44},     {0},             {42, 46, 47, 49},                {0},          20},
    [25] = {{94, 102},            {137, 160},      {51, 97, 98, 99, 100, 163, 164}, {43, 162},    48},
    [26] = {{84},                 {118},           {85, 89, 90, 91, 120, 121},      {36, 123},    38},
    [27] = {{93, 95, 96},         {0},             {92, 97, 98, 100, 101, 102},     {76},         119},
    [28] = {{0},                  {21, 22, 23},    {0},                             {10},         13},
    [29] = {{0},                  {14},            {10, 12},                        {0},          17},
    [31] = {{48, 66},             {47},            {39, 40, 42},                    {62},         14},
    [32] = {{25, 41, 73, 75},     {76},            {34, 35, 74, 80},                {0},          8},
    [33] = {{52, 101},            {0},             {46, 47, 48, 49},                {0},          14},
    [34] = {{88, 107, 108},       {72},            {89, 90, 118, 130},              {92},         94},
    [35] = {{30, 112, 128, 170},  {110, 117},      {57, 96, 97, 98},                {0},          161},
    /* Story Mode. Leave canyon dust, mission gates, ice and the steelwork
     * below the casino glass in their GX passes. */
    [37] = {{22},                 {23},            {10, 11},                        {0},          6},
    [38] = {{9},                  {0},             {10},                            {0},          0},
    [39] = {{0},                  {36},            {5},                             {0},          16},
    [40] = {{0},                  {0},             {3, 5},                          {0},          14},
    [41] = {{118},                {116},           {14, 64, 66},                    {65},         0},
    [42] = {{4},                  {15},            {1, 6, 7},                       {11},         0},
    [43] = {{45},                 {0},             {2, 3},                          {0},          19},
    [44] = {{11, 48},             {0},             {16, 18},                        {0},          40},
    [45] = {{0},                  {3},             {0},                             {0},          6},
};

static BOOL numbered_model(const char* name, const char* prefix) {
    size_t len = strlen(prefix);
    return strncmp(name, prefix, len) == 0 && name[len] >= '0' && name[len] <= '9';
}

u8 cx_surface_kind(s32 course, const char* name, u16 slot) {
    if ((u32)course >= ARRAY_COUNT(s_circuits) || !name) return 0;
    const CircuitSurfaces* c = &s_circuits[course];

    /* Real slot-zero surfaces on the convoy highway and the Grand Prix
     * starting grid. Retain the grid markings through the grate pass.
     * Chapter 4 also has an unprefixed recovery panel. */
    if (!slot) {
        if (course == 40 && numbered_model(name, "C40_ROAD")) return GX_PORT_CIRCUIT_DECK;
        if (course == 43 && strcmp(name, "C43_ROAD16") == 0) return GX_PORT_CIRCUIT_GRATE;
        return 0;
    }
    if (course == 40 && slot == c->charge && strcmp(name, "RECOVER_PANEL") == 0)
        return GX_PORT_CIRCUIT_CHARGE;

    /* One road section in st27.gma was authored under the next course's name. */
    if (!(course == 27 && strcmp(name, "C28_ROAD09Z") == 0) &&
        (name[0] != 'C' || name[1] != '0' + course / 10 || name[2] != '0' + course % 10 || name[3] != '_'))
        return 0;
    name += 4;
    BOOL road = numbered_model(name, "ROAD") || numbered_model(name, "RAINROAD");
    /* Some recovery strips are part of the road instead of a separate plate. */
    BOOL embedded = road && (course == 10 || course == 27 || course == 32);
    if (slot == c->charge && (embedded || strncmp(name, "RECOVER", 7) == 0 ||
                             strncmp(name, "POWER_UP", 8) == 0 || numbered_model(name, "POWERUP")))
        return GX_PORT_CIRCUIT_CHARGE;
    if (road) {
        /* The canyon runouts use the same sandstone as the walls. */
        if (course == 38 && slot == 6) return GX_PORT_CIRCUIT_TERRAIN;
        /* The mirror camera sits below the Grand Prix deck. Its braces
         * would otherwise occlude the towers and rails above the road. */
        if (course == 43 && slot == 5) return GX_PORT_TWIST_UNDERSIDE;
        for (u32 i = 0; i < ARRAY_COUNT(c->deck); i++)
            if (c->deck[i] == slot) return GX_PORT_CIRCUIT_DECK;
        for (u32 i = 0; i < ARRAY_COUNT(c->grate); i++)
            if (c->grate[i] == slot) return GX_PORT_CIRCUIT_GRATE;
    } else if (!numbered_model(name, "GUARDRAIL") && !(course == 10 && numbered_model(name, "GARDRAIL")) &&
               !(course == 34 && numbered_model(name, "LINE"))) {
        return 0;
    }
    for (u32 i = 0; i < ARRAY_COUNT(c->trim); i++)
        if (c->trim[i] == slot) return GX_PORT_CIRCUIT_TRIM;
    if (slot == cx_neon_rail_slot(course)) return GX_PORT_TWIST_BARRIER;
    for (u32 i = 0; i < ARRAY_COUNT(c->rail); i++)
        if (c->rail[i] == slot) return GX_PORT_CIRCUIT_RAIL;
    return 0;
}

void cx_surfaces_prepare(s32 course, Gma* stage) {
    if (!stage || !stage->models) return;
    for (u32 i = 0; i < stage->model_count; i++) {
        const GmaModelEntry* entry = &stage->models[i];
        GmaModel* model = entry->model;
        if (!model || !entry->name || !gma_model_is_native(model) ||
            (model->flags & (GMA_MODEL_EFFECTIVE | GMA_MODEL_SKIN))) continue;
        const GmaMesh* mesh = gma_model_first_mesh(model);
        u32 count = model->opaque_mesh_count + model->translucent_mesh_count;
        for (u32 j = 0; j < count; j++, mesh++) {
            if (!mesh->tex_count || mesh->tex_index[0] >= model->tex_count) continue;
            const GmaTexture* tex = &gma_model_textures(model)[mesh->tex_index[0]];
            if (!tex->tex_obj || (tex->flags & GMA_TEX_DEFERRED)) continue;
            u8 kind = cx_surface_kind(course, entry->name, tex->tpl_index);
            if (!kind) continue;
            /* A road texture can be used both alone and under a cutout mask
             * in a second layer. The latter needs the original GX opacity. */
            if (kind == GX_PORT_CIRCUIT_DECK && j >= model->opaque_mesh_count) kind = GX_PORT_CIRCUIT_GRATE;
            GXPortSetCircuitMaterial(tex->tex_obj, kind, (u8)course);
        }
    }
}
