// The GX pass has already composited the venue's TPL sheets. Use its result
// for the albedo and animation. Only RGB changes here, before the native fog.
float cx_venue_luma(vec3 c) {
  return dot(c, vec3(0.25, 0.63, 0.12));
}

// Triplanar projection onto the sky sphere. Never project from screen
// coordinates: the roll, inverted sections and mirrored view see one sky.
// R is density, G is erosion, B is relief and A carries pinpoints of light.
vec4 cx_weather(vec3 ray, uint course) {
  if ((pu.stage[0].z & (1u << 31)) == 0u) return vec4(0.5, 0.5, 0.5, 0.0);
  vec3 weight = ray * ray;
  weight *= weight;
  weight /= max(dot(weight, vec3(1)), 0.00001);
  vec3 p = ray * vec3(0.68, 1.17, 0.68) + float(course) * vec3(0.214, 0.347, 0.435);
  return texture(tex[7], p.zy) * weight.x + texture(tex[7], p.zx) * weight.y +
         texture(tex[7], p.xy) * weight.z;
}

vec3 cx_venue_sky(vec3 c, vec2 uv, vec3 ray, uint course) {
  // The canyon's 128px dome and 512px cloud veil are superimposed.
  // Add relief only once, behind the existing alpha-blended cloud layer.
  if (course == 38u && pu.texsize[1].x == 512.0)
    return c * vec3(1.04, 1.02, 0.97);
  // Restore local contrast inside the original cloud bands. A luminance
  // difference keeps the brightening independent of the scrolling colour maps.
  vec3 fine = texture(tex[1], uv).rgb;
  vec3 broad = texture(tex[1], uv, 2.25).rgb;
  float detail = cx_venue_luma(fine - broad);
  float light = cx_venue_luma(c);
  float edge = smoothstep(0.0, 0.32, light) * (1.0 - smoothstep(0.83, 1.0, light));
  c += edge * (0.50 * detail + 0.11 * (light - 0.40));
  c += (c - light) * 0.14;
  if (course == 37u) {
    // The simulator sits in a black void. Keep it dark between grid lines
    // and pick up the emerald tracery on the edges of the blue haze.
    float grid = max(0.0, c.g - max(c.r, c.b));
    return c * vec3(0.73, 1.04, 1.14) + vec3(0.12, 0.96, 0.75) *
           (0.32 * grid + edge * (0.14 * max(detail, 0.0) + 0.09 * cx_road_peak(ray.y * 8.0)));
  }
  if (course == 16u || course == 29u || course == 39u) {
    // Casino Palace's sky meshes are a vaulted indoor ceiling and a ring
    // of backlit wall panels. Keep the lattice and its original illumination.
    vec3 bounced = mix(vec3(0.18, 0.42, 0.97), vec3(1.0, 0.42, 0.12),
                       0.5 + 0.5 * sin(ray.x * 7.0 + ray.z * 3.0));
    return c * (0.74 + 0.27 * light) + bounced * edge * 0.17 + max(detail, 0.0) * 0.19;
  }
  vec4 field = cx_weather(ray, course);
  if (course == 24u || course == 32u || course == 28u || course == 45u) {
    // Separate cold starlight from the warmer planetary limbs. Do not light
    // the black texels of the additive nebula and star layers.
    vec3 ivory = course == 28u ? vec3(0.59, 0.77, 1.0) : vec3(0.88, 0.94, 1.0);
    float dust = 0.36 * (field.r - 0.5) + 0.16 * (field.g - 0.5);
    float stars = course == 28u || course == 45u ? 0.0 : field.a * (1.0 - smoothstep(0.06, 0.33, light));
    if (course == 45u) ivory = mix(vec3(0.40, 0.86, 1.0), vec3(1.0, 0.38, 0.73), field.r);
    return c * (0.91 + 0.21 * light + dust) +
           ivory * (0.25 * light * light + 0.36 * max(detail, 0.0) + stars);
  }
  bool sand = course == 25u || course == 26u || course == 38u;
  bool fire = course == 15u || course == 17u;
  bool storm = course == 8u || course == 9u || course == 34u || course == 41u;
  bool port = course == 7u || course == 13u || course == 33u;
  bool sea = course == 14u || course == 27u;
  vec3 haze = fire ? vec3(1.0, 0.34, 0.055) : sand ? vec3(1.0, 0.77, 0.35) :
              port ? vec3(1.0, 0.62, 0.30) : storm ? vec3(0.41, 0.64, 1.0) :
              sea ? vec3(0.63, 0.92, 1.0) : vec3(0.93, 0.87, 0.76);
  // Self-shadowed cloud edges, with the brightest wisps in the original
  // sunlit banks. Keep the solar disc, lightning flashes and weather layers.
  float horizon = cx_road_peak((ray.y - 0.04) * 5.2);
  float overhead = smoothstep(0.0, 0.80, ray.y);
  float wind = field.r + (field.g - 0.5) * 0.43;
  float bank = smoothstep(0.21, 0.74, wind + (light - 0.43) * 0.42);
  float relief = (field.b - 0.5) * 0.62 + (field.g - 0.5) * 0.25;
  float crest = smoothstep(0.0, 0.35, relief) * bank * (1.0 - smoothstep(0.70, 0.97, wind));
  if (course == 40u || course == 42u) {
    // Moonlit cirrus above Big Blue. Port Town has a lower, heavy rain
    // ceiling with sodium spill from the docks on its underside.
    vec3 moon = course == 40u ? vec3(0.32, 0.53, 1.0) : vec3(0.44, 0.72, 0.84);
    vec3 glow = course == 40u ? vec3(0.66, 0.40, 0.86) : vec3(1.0, 0.54, 0.15);
    float exposure = smoothstep(0.005, 0.11, light);
    float cloud = max(0.0, 0.13 * bank + 0.24 * crest + 0.35 * relief);
    return c * (0.65 + 0.39 * wind) + exposure *
           (moon * cloud + glow * horizon * (0.04 + 0.08 * bank));
  }
  vec3 upper = fire ? vec3(0.82, 0.42, 0.29) : (sand ? vec3(0.32, 0.71, 0.95) : vec3(0.32, 0.60, 0.94));
  c *= mix(vec3(1.0), upper, 0.69 * overhead);
  float mask = smoothstep(0.02, 0.25, light) * (1.0 - smoothstep(0.89, 1.04, light));
  vec3 veil = haze * (0.16 * horizon + 0.22 * bank + 0.35 * crest + 0.41 * relief);
  veil -= c * (0.24 - 0.19 * wind);
  if (storm) {
    veil += vec3(0.22, 0.57, 1.0) * (0.18 + 0.30 * crest + 0.65 * max(detail, 0.0));
    mask = max(mask, 0.70 * smoothstep(0.015, 0.13, light));
  }
  if (fire) veil -= vec3(0.06, 0.33, 0.48) * (1.0 - bank);
  if (sand) veil += vec3(0.12, -0.02, -0.06) * horizon;
  if (course == 38u) mask *= 0.68;
  c += mask * veil;
  return c;
}

// GX fades the course during transitions using a final colour multiply.
// Retain it when replacing the older specular and emboss layers.
vec3 cx_canyon_fade() {
  uint last = clamp(pu.misc.x, 1u, 16u) - 1u;
  return pu.stage[last].x == 0x8fe0fu ? vec3(pu.konst[2].rgb) / 255.0 : vec3(1.0);
}

// The single-stage IWA mesh rotates about its own origin. Build its
// material in that frame. The cliff sectors share course coordinates.
vec3 cx_sandstone(vec3 base, vec3 normal, vec2 uv) {
  if ((pu.stage[0].z & (1u << 31)) == 0u) return base;
  bool rolling = pu.misc.x == 1u || (pu.misc.x == 2u && pu.stage[1].x == 0x8fe0fu);
  // Start with just the diffuse sheet and GX lighting.
  base = texture(tex[1], uv).rgb * clamp(v_c0.rgb, 0.0, 1.0);
  vec3 p = v_tc[7] * (rolling ? 16.0 : 1.0);
  vec3 w = normal * normal;
  w *= w;
  w /= max(0.0001, w.x + w.y + w.z);
  // Blend normals in a common frame. Steep walls and shelf tops need
  // different projections to avoid smearing across the change of slope.
  vec3 q = p * vec3(0.009, 0.018, 0.009);
  vec4 x = texture(tex[7], q.zy);
  vec4 y = texture(tex[7], q.xz);
  vec4 z = texture(tex[7], q.xy);
  vec4 rock = x * w.x + y * w.y + z * w.z;
  vec3 slope = w.x * vec3(0, x.g - 0.5, x.r - 0.5)
             + w.y * vec3(y.r - 0.5, 0, y.g - 0.5)
             + w.z * vec3(z.r - 0.5, z.g - 0.5, 0);
  vec4 sand = texture(tex[7], vec2(p.x + p.z * 0.63, p.y - p.z * 0.37) * 0.083);
  float band = p.y * 0.065 + 0.002 * p.x + 0.003 * p.z;
  float bed = band + 0.16 * sin(band * 2.8) + 0.66 * (rock.a - 0.55);
  float width = max(fwidth(bed), 0.0001);
  float seam = fract(bed + 0.5) - 0.5;
  float split = cx_road_line(seam, 0.049, width);
  float lip = cx_road_line(seam - 0.10, 0.055, width);
  float ledge = (0.28 * lip - 0.47 * split) * (1.0 - smoothstep(0.06, 0.35, width));
  vec3 n = normal + 1.65 * (slope - normal * dot(slope, normal));
  n *= inversesqrt(max(dot(n, n), 1.0e-8));
  vec3 sun = vec3(-0.49, 0.74, 0.46);
  // Preserve the rotating boulders' original lighting. The cliffs receive
  // diffuse skylight on upward-facing ledges. No view-dependent term.
  float light = rolling ? 0.98 + 0.46 * dot(n - normal, sun)
                        : 0.72 + 0.38 * max(dot(n, sun), 0.0) + 0.12 * n.y;
  float strata = sin(bed * 1.57) * 0.095 + 0.055 * sin(bed * 7.3);
  float grain = 0.47 * (rock.b - 0.5) + 0.37 * (sand.b - 0.5);
  float relief = ledge * (rolling ? 0.34 : 0.75) + grain + 0.76 * (rock.a - 0.55) + 0.32 * (sand.a - 0.55);
  // Iron oxide in the lower beds and lighter wind-scoured caps. Compress
  // the baked contrast of the old sheet so the fresh relief reads at speed.
  float value = cx_venue_luma(base);
  vec3 mineral = mix(vec3(0.98, 0.83, 0.93), vec3(1.13, 1.15, 1.06),
                     smoothstep(0.14, 0.63, value + strata + 0.45 * relief));
  vec3 sandstone = mix(base, vec3(1.45, 0.86, 0.63) * (value * 0.52 + 0.18), 0.58);
  float diffuse = max(0.32, light + strata + relief);
  return sandstone * mineral * diffuse * smoothstep(0.0, 0.05, value) * cx_canyon_fade();
}

vec3 cx_venue_terrain(vec3 c, vec2 uv, vec3 ray, float rim, uint course) {
  float light = cx_venue_luma(c);
  if (course == 16u || course == 29u || course == 39u) {
    // The bronze centrepiece catches the gold marquee on one side and
    // the cool stage light on the other. Retain the moving searchlights.
    vec3 lamp = mix(vec3(0.32, 0.57, 0.98), vec3(1.0, 0.59, 0.19),
                    smoothstep(-0.2, 0.4, ray.x));
    return c * vec3(1.16, 1.01, 0.90) + lamp * (0.27 * rim + 0.49 * light * light);
  }

  vec3 field = vec3(0.5);
  if ((pu.stage[0].z & (1u << 31)) != 0u) field = texture(tex[7], uv * 2.0).rgb;
  float stone = field.r - 0.5;
  float grain = field.g + field.b - 1.0;
  float scale = smoothstep(0.0, 0.22, light);
  float fine = cx_venue_luma(texture(tex[1], uv).rgb - texture(tex[1], uv, 1.9).rgb);
  if (course == 44u) {
    // Lava shows through the fractured basalt where the source is hottest.
    float cracks = smoothstep(0.26, 0.73, c.r - c.b * 0.65 + 0.21 * grain + 0.26 * fine);
    return c * vec3(1.04, 0.82, 0.76) + scale * (0.46 * fine + 0.11 * grain +
           vec3(1.0, 0.30, 0.055) * (0.63 * cracks * cracks + 0.17 * rim));
  }
  if (course == 40u || course == 42u) {
    // Keep detail in the dock lights below both nocturnal highways.
    return c * (0.94 + 0.32 * stone + 0.51 * light) +
           scale * (0.48 * fine + vec3(0.13, 0.25, 0.43) * (0.09 + 0.17 * rim + 0.18 * grain));
  }
  c += scale * (0.57 * fine + 0.18 * stone + 0.19 * grain);
  if (course == 25u || course == 26u) {
    // Closely spaced ridges bend in the wind. Work in model space so the
    // large sand plane does not repeat one pattern on all 360 UV tiles.
    vec2 dune = v_tc[7].xz;
    float phase = dune.y * 1.62 + 2.9 * sin(dune.x * 0.15 + dune.y * 0.073);
    float ripple = sin(phase) * (1.0 - smoothstep(0.7, 3.0, fwidth(phase)));
    return c * vec3(1.06, 0.99, 0.89) + scale * vec3(1.0, 0.74, 0.38) * (0.058 * ripple + 0.055 * rim);
  }
  if (course == 15u || course == 17u) {
    // Hot seams follow the emissive lava already in the cliff texture.
    float heat = smoothstep(0.02, 0.31, c.r - c.b * 0.75) * smoothstep(0.11, 0.61, c.r);
    vec3 glow = vec3(1.0, 0.34, 0.043) * heat * (0.4 + 0.31 * grain);
    return c * vec3(1.09, 0.92, 0.91) + glow + vec3(0.25, 0.044, 0.012) * rim * scale;
  }
  if (course == 7u || course == 13u || course == 33u || course == 32u) {
    return c + vec3(0.27, 0.46, 0.74) * rim * scale * 0.16;
  }
  // Sunlit leaf margins and cooler forest shadows.
  float leaf = smoothstep(0.01, 0.17, c.g - min(c.r, c.b));
  return c * mix(vec3(0.90, 0.98, 1.10), vec3(1.13, 1.08, 0.85), light) +
         vec3(0.26, 0.48, 0.08) * (0.23 * rim + 0.40 * max(fine, 0.0)) * leaf;
}

vec3 cx_venue_alloy(vec3 c, vec2 uv, float rim, vec3 h, uint course, bool glass) {
  bool casino = course == 16u || course == 29u || course == 39u;
  bool port = course == 7u || course == 13u || course == 33u || course == 42u;
  bool sea = course == 14u || course == 27u;
  bool fire = course == 15u || course == 17u;
  bool sand = course == 25u || course == 26u;
  bool storm = course == 8u || course == 9u || course == 34u || course == 41u;
  bool aero = course == 5u || course == 21u || course == 31u;
  bool plant = course == 10u || course == 11u || course == 35u;
  vec3 key = casino ? vec3(1.0, 0.60, 0.19) : port ? vec3(1.0, 0.63, 0.31) :
             sea ? vec3(0.51, 0.95, 1.0) : fire ? vec3(1.0, 0.30, 0.064) :
             sand ? vec3(1.0, 0.77, 0.38) : storm ? vec3(0.52, 0.67, 1.0) :
             plant ? vec3(0.70, 1.0, 0.57) : aero ? vec3(1.0, 0.83, 0.61) : vec3(0.50, 0.73, 1.0);
  vec3 fill = fire ? vec3(0.78, 0.40, 0.33) : vec3(0.39, 0.60, 0.91);
  if (course == 37u) key = vec3(0.16, 1.0, 0.65);
  if (course == 39u) fill = vec3(0.65, 0.32, 1.0);
  if (course == 40u) key = vec3(1.0, 0.71, 0.29);
  if (course == 41u) fill = vec3(0.74, 0.30, 0.16);
  float reflection = h.x + 0.56 * h.z;
  float glint = cx_road_peak(34.0 * reflection);
  vec3 env = fill * (0.075 + 0.38 * rim + 0.13 * cx_road_peak(5.5 * reflection));
  env += key * (0.41 * glint + 0.21 * cx_road_peak(7.0 * (h.y + 0.18 * h.z)));
  float light = cx_venue_luma(c);
  vec2 texels = uv * pu.texsize[1].xy;
  if (course == 44u) {
    // Horns and ribs are carved, not assembled from panels. Use the pool's
    // upward bounce on undersides and a hot grazing edge along the silhouette.
    float grain = cx_road_grain(texels, fwidth(texels));
    float under = max(-v_tc[5].y, 0.0);
    return c * (0.89 + 0.42 * light + 0.19 * grain) +
           vec3(1.0, 0.39, 0.10) * (0.09 * glint + 0.28 * rim + 0.16 * under);
  }
  // Match Aeropolis' 100 by 500 m tower belts and the shorter, wider
  // rows of Port Town's office blocks. Mask subpixel mullions by footprint.
  vec2 grid = glass ? (aero ? vec2(16.0, 48.0) : port ? vec2(32.0, 18.0) : vec2(10.0, 12.0)) :
                      clamp(floor(pu.texsize[1].xy * 0.03125), vec2(2.0), vec2(10.0));
  // The night courses stretch a single sheet over an entire tower. Keep
  // the lit floors close to the height of the baked window bands.
  bool night = course == 40u || course == 42u;
  if (glass && night)
    grid = vec2(24.0, clamp(24.0 * pu.texsize[1].y / max(pu.texsize[1].x, 1.0), 32.0, 80.0));
  vec2 p = uv * grid;
  vec2 fw = max(fwidth(p), vec2(0.00001));
  vec2 d = fract(p + 0.5) - 0.5;
  float detail = (1.0 - smoothstep(0.29, 0.88, max(fw.x, fw.y))) * smoothstep(0.0, 0.001, min(fw.x, fw.y));
  float joint = max(cx_road_line(d.x, 0.036, fw.x), cx_road_line(d.y, 0.040, fw.y));
  float bevel = max(cx_road_line(d.x - 0.041, 0.012, fw.x), cx_road_line(d.y - 0.044, 0.012, fw.y));
  float lit = cx_city_hash(floor(p));
  if (glass) {
    float office = cx_city_hash(vec2(floor(p.x * 0.25), floor(p.y)));
    float panel = cx_road_line(d.y + 0.30, 0.040, fw.y);
    float lamps = smoothstep(0.57, 0.90, 0.64 * office + 0.36 * lit);
    if (night) lamps *= 1.0 - 0.72 * smoothstep(0.26, 0.66, light);
    vec3 room = mix(fill, key, smoothstep(0.31, 0.77, lit));
    vec3 windows = (0.74 + 0.18 * lit) * c + 0.60 * env;
    if (course != 32u) windows += room * lamps * (0.44 + 0.58 * panel) * (1.0 - 0.42 * light);
    windows = windows * (1.0 - 0.55 * joint) + bevel * (0.12 * fill + 0.24 * env);
    return mix(c * 0.90 + env * 0.31, windows, detail);
  }
  float brush = cx_road_grain(texels, fwidth(texels));
  vec3 plate = c * (0.77 + 0.21 * light + 0.13 * brush + 0.08 * detail * lit);
  float spec = 0.22 + 0.28 * smoothstep(0.0, 0.52, light);
  plate += spec * env * (1.0 + 0.36 * brush);
  return plate * (1.0 - 0.35 * joint * detail) + (0.10 * fill + 0.22 * env) * bevel * detail;
}

vec3 cx_venue_water(vec3 c, vec2 uv, float rim, vec3 ray, uint course) {
  if (course == 28u || course == 45u) {
    // Phantom Road's cube field keeps its pulsing RGB trails. Trace each
    // outer edge in the local 0..1 face UVs, retaining the dark interior.
    vec2 p = abs(fract(uv) - 0.5);
    vec2 fw = max(fwidth(uv), vec2(0.00001));
    float edge = max(cx_road_line(0.5 - p.x, 0.008, fw.x), cx_road_line(0.5 - p.y, 0.008, fw.y));
    vec3 hue = mix(vec3(0.23, 0.92, 1.0), vec3(0.88, 0.26, 1.0), 0.5 + 0.5 * ray.y);
    if (course == 45u) {
      // Follow each cube's own RGB cycle and split the lit lip into two
      // bands. Fade as the edges merge in the distance.
      float peak = max(c.r, max(c.g, c.b));
      vec3 tint = mix(hue, c / max(peak, 0.12), 0.67);
      float bevel = max(cx_road_line(0.478 - p.x, 0.005, fw.x), cx_road_line(0.478 - p.y, 0.005, fw.y));
      float fade = 1.0 - smoothstep(0.028, 0.22, max(fw.x, fw.y));
      return c * (1.06 + 0.32 * rim) + tint * (0.07 * rim + fade * (0.35 * edge + 0.14 * bevel));
    }
    return c * (0.87 + 0.19 * rim) + hue * (0.055 * rim + 0.23 * edge);
  }
  if (course == 44u) {
    // Both layers already flow. Follow the actual hot fissures on each.
    float heat = smoothstep(0.22, 0.92, c.r * 0.58 + c.g * 0.42);
    return c * vec3(1.07, 0.86, 0.62) + heat * vec3(0.31, 0.18, 0.04) +
           heat * heat * vec3(0.20, 0.31, 0.26);
  }
  // Big Blue's first UV layer is animated in bg_big. Derive wave crests
  // from that same scroll so the extra highlights track the original swells.
  vec2 p = uv * vec2(25.13274, 50.26548);
  float chop = sin(p.y + 1.7 * sin(p.x)) + 0.46 * sin(p.x * 2.0 - 3.0 * p.y);
  float detail = 1.0 - smoothstep(0.28, 2.7, max(fwidth(p.x), fwidth(p.y)));
  float crest = smoothstep(0.85, 1.43, chop) * detail;
  vec3 shallow = vec3(0.018, 0.68, 0.73);
  vec3 sky = vec3(0.53, 0.81, 1.0);
  float light = cx_venue_luma(c);
  if (course == 40u) {
    vec3 reflection = mix(vec3(0.16, 0.34, 0.67), vec3(1.0, 0.61, 0.18), smoothstep(0.09, 0.36, c.r));
    return c * 1.08 + reflection * (0.12 * rim + 0.11 * crest) * smoothstep(0.0, 0.08, light);
  }
  vec3 water = mix(c * vec3(0.88, 0.96, 1.09), shallow * light, 0.14 * detail);
  water += sky * (0.19 * rim + 0.16 * crest) * smoothstep(0.0, 0.30, light);
  return water + vec3(1.0, 0.96, 0.84) * crest * cx_road_peak((ray.x + 0.41 * ray.z) * 5.0) * 0.44;
}

vec3 cx_venue(vec3 base, vec2 uv, uint kind, uint course) {
  vec3 ray = v_tc[6] * inversesqrt(max(dot(v_tc[6], v_tc[6]), 1.0e-8));
  vec3 normal = v_tc[5] * inversesqrt(max(dot(v_tc[5], v_tc[5]), 1.0e-8));
  if (course == 38u && kind == 27u) return clamp(cx_sandstone(base, normal, uv), 0.0, 1.0);
  float rim = 1.0 - min(1.0, abs(dot(ray, normal)));
  rim *= rim;
  vec3 colour;
  if (kind == 26u) colour = cx_venue_sky(base, uv, ray, course);
  else if (kind == 27u) colour = cx_venue_terrain(base, uv, ray, rim, course);
  else if (kind == 28u || kind == 29u) colour = cx_venue_alloy(base, uv, rim, reflect(ray, normal), course, kind == 29u);
  else if (kind == 30u) {
    // Keep black transparent texels black even on additive signs and lamps.
    float power = max(base.r, max(base.g, base.b));
    vec3 halo = texture(tex[1], uv, 1.8).rgb * smoothstep(0.0, 0.18, power);
    colour = base * (1.10 + 0.17 * power) + (1.0 - base) * (0.17 * halo + 0.09 * power * power);
  } else colour = cx_venue_water(base, uv, rim, ray, course);
  return clamp(colour, 0.0, 1.0);
}
