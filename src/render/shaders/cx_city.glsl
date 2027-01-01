// Mute City I. Keep room lights, cladding and mullions fixed to the model
// through the roll. Use screen-space footprints to resolve the narrow trim.
float cx_city_line(float d, float halfWidth, float pixel) {
  float radius = max(halfWidth, pixel * 0.5);
  float aa = max(pixel * 0.58, 0.0001);
  return (halfWidth / radius) * (1.0 - smoothstep(radius - aa, radius + aa, abs(d)));
}

float cx_city_hash(vec2 address) {
  vec3 p = fract(address.xyx * vec3(0.1031, 0.11369, 0.13787));
  p += dot(p, p.yzx + 19.19);
  return fract((p.x + p.y) * p.z);
}

// The same panorama that lights the track. A blurred mip keeps distant
// specular highlights stable, while the polished rims pick up sharper light.
vec3 cx_city_reflection(vec3 ray, vec3 normal) {
  vec3 r = reflect(ray, normal);
  float rim = 1.0 - min(abs(dot(normal, ray)), 1.0);
  vec3 env = vec3(0.13, 0.24, 0.42) * smoothstep(-0.2, 0.65, r.y);
  if ((pu.stage[0].z & (1u << 31)) != 0u) {
    float blur = 2.4 + 1.8 * smoothstep(220.0, 900.0, -v_charge.z);
    env = cx_sky(r, blur) * smoothstep(-0.25, 0.02, r.y);
  }
  float key = r.x + 0.37 * r.z;
  float soft = 1.0 / (1.0 + 32.0 * key * key);
  float glint = 1.0 / (1.0 + 1200.0 * key * key);
  float pink = r.z - 0.43 * r.x;
  vec3 sky = env * env * (0.37 + 0.55 * rim) + vec3(0.083, 0.119, 0.17) * soft;
  sky += vec3(0.64, 0.84, 1.0) * (0.97 * rim * rim * rim * rim + 0.49 * glint);
  return sky + vec3(0.27, 0.06, 0.07) / (1.0 + 74.0 * pink * pink);
}

vec3 cx_city_glass(vec3 base, vec2 uv, vec2 pixel, vec3 ray, vec3 n, vec3 sky) {
  // Distant pylons have a second texture for the opacity mask and a
  // reflection map. Their UVs wrap once per face, rather than around a ring.
  bool distant = pu.misc.x >= 3u;
  vec2 grid = distant ? vec2(7.0, 2.0) : vec2(24.0, 2.0);
  if (!distant && pu.texsize[1].x > 64.0) {
    // The new continuous spire glazing spans four repeats around a tower.
    // The small original inset galleries share the same texture dimensions.
    grid = v_tc[7].y > 140.0 ? vec2(16.0, 2.0) : vec2(6.0, 1.0);
  }
  vec2 p = uv * grid;
  vec2 px = max(pixel * grid, vec2(0.0001));
  vec2 cell = fract(p);
  vec2 id = floor(p);
  vec2 detail = 1.0 - smoothstep(vec2(0.24), vec2(0.96), px);
  float visible = detail.x * detail.y;

  // A suite spans several panes. Floor and suite lights are correlated, while
  // individual desks and lights behind the glass differ within each suite.
  float floorLight = cx_city_hash(vec2(id.y, 3.7));
  float suite = cx_city_hash(vec2(floor(id.x * 0.25), id.y + 7.0));
  float room = cx_city_hash(id + 14.0);
  if (distant) {
    // The left and right wings of the original distant towers share UVs.
    // Vary their occupancy in local space so the lighting doesn't repeat.
    float wing = smoothstep(-78.0, 78.0, v_tc[7].x);
    suite = mix(suite, cx_city_hash(vec2(floor(id.x * 0.25), id.y + 31.0)), wing);
    room = mix(room, cx_city_hash(id + 28.0), wing);
  }
  float lit = smoothstep(0.27, 0.56, suite * 0.74 + floorLight * 0.26);
  float warmth = 0.52 * floorLight + 0.53 * suite;
  float tungsten = smoothstep(0.60, 0.74, warmth);
  vec3 light = mix(vec3(0.23, 0.64, 1.0), vec3(0.96, 0.97, 1.0), 0.88 * room);
  light = mix(light, vec3(1.48, 0.85, 0.36), tungsten);
  light *= (0.045 + 1.02 * lit) * (0.21 + 0.84 * room);
  // When distant panes merge, preserve the suite lighting until a whole
  // suite also falls below a pixel. This keeps small rings legible at speed.
  float suites = detail.y * (1.0 - smoothstep(0.28, 0.94, px.x * 0.25));
  vec3 bank = mix(vec3(0.31, 0.65, 0.99), vec3(1.0, 0.73, 0.48), tungsten);
  bank *= 0.18 + 0.73 * suite;
  light = mix(mix(vec3(0.19, 0.28, 0.39), bank, suites), light, visible);

  // Offset the partitions behind the mullions along the sightline. The dark
  // silhouettes and the ceiling lights slide behind the reflective outer skin.
  float along = dot(ray.xz, vec2(-n.z, n.x));
  float back = p.x + 0.47 * along;
  float prop = cx_city_hash(vec2(floor(back * 1.8), id.y + 33.3));
  float divider = cx_city_line(fract(back * 0.5 + 0.5) - 0.5, 0.024, px.x * 0.5);
  float height = 0.76 - 0.32 * prop;
  float desk = smoothstep(height - px.y, height + px.y, cell.y);
  float width = cx_city_line(fract(back * 1.8) - 0.5, 0.16 + 0.18 * room, px.x * 1.8);
  float occlusion = 1.0 - visible * (0.71 * desk * width + 0.21 * divider);
  float pane = cx_city_line(cell.y - 0.52, 0.253, px.y);
  float ceiling = cx_city_line(cell.y - 0.29, 0.044, px.y);
  float sill = cx_city_line(cell.y - 0.82, 0.017, px.y);
  float trim = cx_city_line(cell.y - 0.16, 0.024, px.y);
  float post = cx_city_line(fract(p.x + 0.5) - 0.5, 0.086, px.x);
  float column = cx_city_line(fract(p.x * 0.25 + 0.5) - 0.5, 0.034, px.x * 0.25);
  float lip = cx_city_line(fract(p.x + 0.385) - 0.5, 0.023, px.x);
  vec3 steel = vec3(0.023, 0.036, 0.057) + sky * 0.21;
  vec3 color = steel + base * vec3(0.04, 0.062, 0.088);
  color += light * occlusion * mix(0.38, 0.073 + 1.03 * pane + 0.63 * ceiling, detail.y);
  color += sky * (0.14 + pane * 0.27) + vec3(0.39, 0.51, 0.68) * (sill + 0.45 * trim);
  color = mix(color, steel * 0.52, max(post, column) * detail.x);
  return color + (vec3(0.19, 0.27, 0.32) + sky) * lip * visible;
}

vec3 cx_city_metal(vec3 base, vec2 uv, vec2 pixel, vec3 sky) {
  // Longitudinal cladding with a dark return and a light-catching rolled lip.
  // Some original trim collapses one axis to a single texel.
  vec2 scale = vec2(8.0, 1.0);
  vec2 p = uv * scale;
  vec2 px = max(pixel * scale, vec2(0.00001));
  vec2 valid = smoothstep(vec2(0.0), 0.018 * px.yx + 0.0003, px);
  vec2 detail = valid * (1.0 - smoothstep(vec2(0.32), vec2(1.0), px));
  vec2 seam = fract(p + 0.5) - 0.5;
  float joint = cx_city_line(seam.x, 0.025, px.x) * detail.x;
  float lip = cx_city_line(seam.x - 0.037, 0.009, px.x) * detail.x;
  float gasket = cx_city_line(seam.y, 0.087, px.y) * detail.y;
  float rim = cx_city_line(seam.y + 0.071, 0.017, px.y) * detail.y;
  float reveal = cx_city_line(seam.y - 0.088, 0.014, px.y) * detail.y;
  float panel = cx_city_hash(floor(p) + 35.0) * detail.x * detail.y;
  float fade = 1.0 - smoothstep(0.08, 0.36, px.y);
  float stud = cx_city_line(abs(seam.x) - 0.09, 0.016, px.x) *
               cx_city_line(seam.y - 0.14, 0.012, px.y) * fade;
  vec3 metal = vec3(0.014, 0.018, 0.034) + base * vec3(0.22, 0.25, 0.34);
  metal += sky * (0.48 + 0.31 * panel) + vec3(0.021, 0.027, 0.035) * panel;
  metal *= 1.0 - 0.71 * max(joint, gasket);
  metal += (vec3(0.42, 0.51, 0.66) + sky) * (0.66 * lip + 0.95 * rim + 0.31 * reveal + stud);
  // Recessed navigation lights on alternate maintenance galleries.
  float lamp = cx_city_line(seam.y - 0.19, 0.022, px.y) *
               cx_city_line(fract(p.x * 0.25) - 0.37, 0.036, px.x * 0.25);
  float housing = smoothstep(0.003, 0.011, min(px.x, px.y));
  metal += vec3(1.0, 0.075, 0.025) * lamp * detail.x * detail.y * housing;
  // The three projecting observation rims are 47.05 m apart. Broaden the
  // obstruction lamps over their actual metal housings as the tower recedes.
  vec3 local = v_tc[7];
  float radius = length(local.xz);
  float edge = (1.0 - smoothstep(0.20, 1.5, abs(radius - 15.9))) * step(1.03, uv.y);
  float deck = mod(local.y + 2.66 + 23.525, 47.05) - 23.525;
  float interval = fract(uv.x * 2.0 + 0.5) - 0.5;
  float core = cx_city_line(deck, 0.48, fwidth(local.y)) * cx_city_line(interval, 0.12, pixel.x * 2.0);
  float spread = 1.0 / (1.0 + 1.8 * deck * deck + 26.0 * interval * interval);
  metal += edge * (vec3(1.0, 0.20, 0.09) * core + vec3(0.49, 0.015, 0.008) * spread);
  return metal;
}

ivec3 cx_city(ivec3 rgb, uint kind) {
  vec2 uv = v_tc[0].xy;
  vec2 pixel = fwidth(uv);
  vec3 color = vec3(rgb) / 255.0;
  if (kind == 2u) {
    // Mip glow leaves the GX mask and animated scroll intact. Individual
    // display lines only become visible close to large signs.
    vec3 glow = texture(tex[1], uv, 1.6).rgb;
    color += (1.0 - color) * (0.09 * glow + 0.06 * color);
    float pitch = pu.texsize[1].y * 2.0;
    float led = smoothstep(12.0, 32.0, pitch) * (1.0 - smoothstep(0.14, 0.58, pixel.y * pitch));
    color *= 1.0 + 0.075 * led * sin(6.2831853 * uv.y * pitch);
  } else {
    vec3 ray = v_tc[6] * inversesqrt(max(dot(v_tc[6], v_tc[6]), 1.0e-8));
    vec3 n = v_tc[5] * inversesqrt(max(dot(v_tc[5], v_tc[5]), 1.0e-8));
    vec3 sky = cx_city_reflection(ray, n);
    if (kind == 1u) color = cx_city_glass(color, uv, pixel, ray, n, sky);
    else color = cx_city_metal(color, uv, pixel, sky);
  }
  return ivec3(round(clamp(color, 0.0, 1.0) * 255.0));
}
