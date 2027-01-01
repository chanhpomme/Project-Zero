// The upper and lower strips share a sheet. The original additive pass still
// controls animation and opacity. Focus it into glass tubes with metal ferrules.
vec3 cx_twist_barrier(vec3 color, vec2 uv) {
  bool upper = uv.y < 0.5;
  float y = uv.y - (upper ? 0.176 : 0.824);
  vec2 fw = max(fwidth(uv), vec2(0.00001));
  float core = cx_road_line(y + 0.007, 0.009, fw.y);
  float glint = cx_road_line(y + 0.090, 0.004, fw.y);
  float glass = cx_road_line(y, 0.097, fw.y);
  float halo = 1.0 - smoothstep(0.025, 0.176, abs(y));
  float joint = fract(uv.x * 64.0 + 0.50 + 0.13 * y) - 0.50;
  float band = cx_road_line(joint, 0.015, fw.x * 64.0);
  float rim = cx_road_line(joint + 0.013, 0.005, fw.x * 64.0);
  vec3 tube = upper ? vec3(1.0, 0.012, 0.42) : vec3(1.0, 0.008, 0.046);
  vec3 light = tube * (0.19 + 0.75 * glass + 0.22 * halo);
  light += vec3(0.38, 0.053, 0.089) * halo + vec3(0.46, 0.57, 0.62) * core;
  light = light * (1.0 - 0.72 * band) + vec3(0.49, 0.56, 0.78) * (0.67 * rim + glint);
  return mix(light * (0.56 + 0.54 * color.r), color, smoothstep(0.08, 0.30, fw.y));
}

// In the first UV layer one tile is about 66 m across by 32 m long. Give
// the moving recharge bands a glass cover with a backlit edge and recessed
// cells. The GX bands remain legible as the individual cells go subpixel.
vec3 cx_twist_charge(vec3 color, vec2 uv) {
  const vec2 period = vec2(1.0, 1.7320508);
  vec2 p = uv * vec2(22.0, 6.0 * period.y);
  vec2 pixel = fwidth(p);
  float width = max(max(pixel.x, pixel.y), 0.001);
  vec2 a = abs(mod(p, period) - 0.5 * period);
  vec2 b = abs(mod(p + 0.5 * period, period) - 0.5 * period);
  vec2 h = dot(a, a) < dot(b, b) ? a : b;
  float edge = 0.5 - max(h.x, dot(h, vec2(0.5, 0.8660254)));
  float seam = cx_road_line(edge, 0.021, width);
  float lip = cx_road_line(edge - 0.042, 0.014, width);
  float detail = 1.0 - smoothstep(0.10, 0.39, width);
  float light = max(color.r, color.b);
  float border = min(p.x, 22.0 - p.x);
  float rim = cx_road_line(border - 0.088, 0.038, max(pixel.x, 0.001));
  float halo = cx_road_peak(border * 2.9);
  if ((pu.stage[0].z & (1u << 30)) != 0u) {
    vec3 gloss = cx_road_reflections(0.0, normalize(v_tc[6]), normalize(v_tc[5]));
    return gloss * (0.25 / 255.0) * (1.0 - seam * detail);
  }
  vec3 panel = color * (1.0 - 0.48 * seam * detail);
  panel += vec3(0.36, 0.13, 0.40) * (0.32 + light) * lip * detail;
  return panel + vec3(0.95, 0.24, 0.74) * (0.77 * rim + 0.19 * halo);
}

// Serial Gaps. The copper tunnel wraps around the entire vehicle. Keep the
// warm and cool banks driven by the original illuminated panels and scrolling
// light maps. Their joints and mounting rails follow the tunnel's own UVs.
vec3 cx_tunnel(vec3 base, vec2 uv, uint kind) {
  if (kind == 17u) {
    float width = max(fwidth(uv.y), 0.0001);
    float lamp = cx_road_line(uv.y, 0.24, width);
    float rim = cx_road_line(abs(uv.y) - 0.31, 0.032, width);
    float bright = max(base.r, max(base.g, base.b));
    vec3 glass = base * (0.85 + 0.42 * lamp) + bright * (0.36 * lamp + 0.27 * rim);
    return glass * (1.0 - 0.68 * cx_road_line(abs(uv.y) - 0.39, 0.052, width));
  }
  // Side belt U runs along the tunnel. Floor and lining V run along it.
  bool belt = pu.texsize[1].y < 192.0;
  vec2 panel = belt ? uv.yx : uv;
  vec2 p = panel * vec2(belt ? 3.0 : 6.0, 4.0);
  vec2 pixel = max(fwidth(p), vec2(0.0001));
  vec2 d = fract(p + 0.5) - 0.5;
  float seam = max(cx_road_line(d.x, 0.012, pixel.x), cx_road_line(d.y, 0.008, pixel.y));
  float lip = max(cx_road_line(d.x - 0.016, 0.005, pixel.x), cx_road_line(d.y + 0.011, 0.004, pixel.y));
  float worn = cx_road_grain(panel * 512.0, fwidth(panel) * 512.0);
  float fade = 1.0 - smoothstep(0.19, 0.65, max(pixel.x, pixel.y));
  float facing = abs(dot(normalize(v_tc[4]), normalize(v_charge.xyz)));
  vec3 metal = base * (0.55 + 0.37 * (1.0 - facing) + 0.10 * worn);
  metal += vec3(0.033, 0.048, 0.079) * (1.0 - facing);
  if (belt) {
    float edge = abs(panel.x);
    float w = pixel.x / 3.0;
    float strip = cx_road_line(edge - 0.87, 0.014, w);
    float recess = cx_road_line(edge - 0.87, 0.062, w);
    metal *= 1.0 - 0.74 * recess;
    metal += (0.9 * strip + 0.1 * recess) * vec3(0.49, 0.91, 1.0);
  }
  if (kind == 20u && (pu.stage[0].z & (1u << 30)) != 0u)
    metal = cx_road_reflections(worn, normalize(v_tc[6]), normalize(v_tc[5])) * (0.37 / 255.0);
  else
    metal += vec3(0.48, 0.36, 0.24) * (lip * fade);
  return metal * (1.0 - 0.64 * seam * fade);
}

ivec3 cx_circuit(ivec3 rgb, uint kind, uint course);

ivec3 cx_twist(ivec3 rgb, uint order) {
  // GXPortTwistMaterial in the spare bits of TEV stage 0. Only affect avdisp's
  // first layer (map 1, coord 0). Other draws may still have map 1 bound.
  uint material = (order >> 25) & 31u;
  if (material == 0u || (order & 255u) != 0x10u) return rgb;
  if (material >= 21u) return cx_circuit(rgb, material, pu.stage[1].z >> 25);
  if (material <= 4u || material == 18u) return cx_road(rgb, material == 18u ? 1u : material);
  if (material <= 7u) return cx_city(rgb, material - 4u);
  vec3 color = vec3(rgb) / 255.0;
  if (material == 8u) color = cx_twist_barrier(color, v_tc[0].xy);
  // The emissive sheet can tile twice in U. Its second UV layer always
  // spans the full lane. Only the opaque substrate receives the mirror.
  if (material == 9u) color = cx_twist_charge(color, vec2(v_tc[1].x, v_tc[0].y));
  if (material == 19u && (order & (1u << 30)) != 0u)
    color = cx_road_reflections(0.0, normalize(v_tc[6]), normalize(v_tc[5])) * (0.24 / 255.0);
  if (material == 16u || material == 17u || material == 20u)
    color = cx_tunnel(color, v_tc[0].xy, material);
  return ivec3(round(clamp(color, 0.0, 1.0) * 255.0));
}
