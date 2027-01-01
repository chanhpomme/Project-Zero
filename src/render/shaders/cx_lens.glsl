// Integrate a pixel footprint in linear light before building the roughness
// mips. Preserve small, bright and saturated light sources in the reduction.
vec4 cx_cockpit_sample(vec2 p) {
  vec3 c = texture(efb_color,p*pc.inv.xy).rgb;
  float peak = max(c.r,max(c.g,c.b));
  float luminous = smoothstep(0.66,1.0,peak);
  return vec4(c*c*(0.28+0.72*luminous),luminous);
}

vec4 cx_cockpit_capture(vec2 p) {
  vec2 stepSize = 0.25*fwidth(p);
  vec2 other = vec2(stepSize.x,-stepSize.y);
  return 0.25*(cx_cockpit_sample(p-stepSize)+cx_cockpit_sample(p+stepSize)+
               cx_cockpit_sample(p-other)+cx_cockpit_sample(p+other));
}

// Display-only lens scatter. Isolate emissive peaks before spreading them so
// diffuse highlights and the dark metal between lights keep their contrast.
// Offsets are measured in native pixels for a consistent radius at every scale.
vec3 cx_light_sample(vec2 p) {
  vec2 low = pc.src.xy + 0.5;
  vec3 c = texture(efb_color, clamp(p, low, pc.src.xy + pc.src.zw - 0.5) * pc.inv.xy).rgb;
  float peak = max(c.r, max(c.b, c.g));
  float power = smoothstep(0.66, 1.0, peak);
  // Preserve green instrument text. Blue arc lamps and red rails can bloom even
  // with low Rec. 709 luminance.
  float chroma = max(c.r, c.b) - min(c.r, min(c.g, c.b));
  return c * c * power * (0.055 + 0.945 * smoothstep(0.07, 0.68, chroma));
}

vec3 cx_lens(vec2 p, vec3 c) {
  vec2 scale = vec2(float(pc.info.z), pc.inv.z);
  vec3 scatter = vec3(0.0);
  // Opposed taps on a spiral approximate an elliptical point-spread function.
  // Use pairs to keep the centre of a moving highlight from drifting.
  vec2 dir = vec2(1.0, 0.0);
  for (int i = 0; i < 12; ++i) {
    float r = float(i) / 11.0;
    vec2 d = scale * dir * vec2(1.14, 0.86) * (0.58 + 3.8 * r * r);
    scatter += (cx_light_sample(p + d) + cx_light_sample(p - d)) * (1.0 - 0.55 * r);
    dir = mat2(0.36236, 0.93204, -0.93204, 0.36236) * dir;
  }
  scatter *= 1.0 / 17.4;
  vec3 linear = c * c;
  // A soft shoulder preserves the colour of the filaments while scattering
  // into dark neighbours. Avoid lifting the black level outside the glow.
  linear += 0.19 * scatter * smoothstep(vec3(0.0), vec3(0.12), scatter) * (1.0 - linear);
  return sqrt(clamp(linear, 0.0, 1.0));
}
