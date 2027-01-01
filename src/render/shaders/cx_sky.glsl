// The sky dome and horizon skirt have unrelated UVs and radii. Project the same
// world ray on both so the aurora and the distant city stay fixed through a roll.
// Crossfade the two ends of the panorama in a small overlap (three sectors per turn).
vec3 cx_sky(vec3 direction, float lod) {
  vec3 ray = normalize(direction);
  float heading = atan(ray.x, -ray.z + 1.0e-7) * 0.159154943;
  float elevation = asin(clamp(ray.y, -1.0, 1.0));
  float u = fract(heading * 3.0 + 0.43) * 0.94;
  // Give the distant tower belt more vertical space than the upper sky.
  // A steep bank on Sonic Oval looks almost straight up. Roll the last
  // third of the panorama over the dome without moving the city belt.
  float cap = max(elevation - 0.50, 0.0);
  float latitude = elevation - 0.77 * cap * cap / (0.12 + cap);
  float v = mix(0.998 - 0.78 * elevation, 1.094 - 1.28 * latitude, smoothstep(0.17, 0.43, elevation));
  vec3 colour = textureLod(tex[7], vec2(u, v), lod).rgb;
  // Recover the contrast of small lights on the skyline at grazing angles.
  float skyline = smoothstep(0.74, 0.87, v);
  if (lod == 0.0 && skyline > 0.0) {
    vec3 local = textureLod(tex[7], vec2(u, v), 1.6).rgb;
    vec3 detail = colour - local;
    float trim = smoothstep(0.0, 0.06, u) * (1.0 - smoothstep(0.88, 0.94, u));
    colour += skyline * trim * (0.50 * detail + 0.56 * max(detail, 0.0));
  }
  if (u < 0.06) {
    vec3 other = textureLod(tex[7], vec2(u + 0.94, v), lod).rgb;
    colour = mix(other, colour, smoothstep(0.0, 0.06, u));
  }
  // Fade the last row of stars to deep blue at the zenith.
  colour = mix(colour, vec3(0.014, 0.045, 0.105), smoothstep(1.05, 1.51, elevation));
  colour *= mix(vec3(1.0), vec3(1.17, 1.09, 1.08), skyline);
  return colour;
}

ivec4 cx_atmosphere(ivec4 gx, uint order) {
  uint tag = (order >> 25) & 31u;
  if (tag < 10u || tag > 15u || (order & 255u) != 0x10u) return gx;
  if (tag == 15u) {
    // Red obstruction lights. Keep their source quads and blink animation.
    vec2 d = abs(v_tc[0].xy - 0.5);
    float r = length(d);
    float star = (1.0 - smoothstep(0.0, 0.043, min(d.x, d.y))) * (1.0 - smoothstep(0.0, 0.49, r));
    float core = 1.0 - smoothstep(0.012, 0.105, r);
    vec3 bulb = vec3(1.0, 0.24, 0.21) * star + vec3(1.0, 0.94, 0.89) * core;
    float strength = clamp(0.08 * float(gx.r + gx.a), 0.0, 1.0);
    vec3 glow = vec3(gx.rgb) * vec3(2.4, 1.1, 1.1) + 255.0 * strength * bulb;
    return ivec4(min(vec3(255.0), glow), min(255.0, float(gx.a) + 255.0 * strength * max(star, core)));
  }
  if (tag == 14u) {
    // Keep the original star positions, tightening their billboard halos.
    float r = length(v_tc[0].xy - 0.5);
    return ivec4(vec3(gx.rgb) * (1.0 - smoothstep(0.04, 0.27, r)), gx.a);
  }
  if ((order & (1u << 31)) == 0u) return gx;
  vec3 ray = normalize(v_tc[6]);
  if (tag == 13u) {
    // The existing ground mesh supplies parallax below the track. Use mirrored
    // tiles and mipmaps to keep the lights steady when looking along the plane.
    vec3 street = texture(tex[7], v_tc[7].xz * 0.00019 + vec2(0.41, 0.33)).rgb;
    vec3 haze = vec3(0.13, 0.23, 0.36);
    street *= vec3(0.82, 0.90, 0.95) + 0.56 * street;
    street = mix(street, haze, 0.35 * smoothstep(-0.45, 0.0, ray.y));
    return ivec4(round(min(street, 1.0) * 255.0), gx.a);
  }
  vec3 sky = cx_sky(ray, 0.0);
  float opacity = smoothstep(-0.095, 0.04, ray.y);
  if (tag == 12u) {
    // The original moving clouds are a thin veil over the nearer districts.
    vec3 cloud = vec3(gx.rgb) / 255.0;
    float mist = (1.0 - opacity) * (0.095 + 0.27 * cloud.b);
    sky = (sky * opacity + mist * (vec3(0.12, 0.19, 0.30) + 0.4 * cloud)) / max(opacity + mist, 0.001);
    opacity += mist;
  }
  return ivec4(round(clamp(vec4(sky, opacity), 0.0, 1.0) * 255.0));
}
