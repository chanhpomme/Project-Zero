// Mute City. Keep the grating and joints in TPL texel coordinates. Measure the
// footprint before wrapping so detail fades smoothly at every mirrored seam.
float cx_road_line(float distanceToCentre, float halfWidth, float footprint) {
  float cover = (halfWidth + 0.5 * footprint - abs(distanceToCentre)) / footprint;
  return clamp(cover, 0.0, min(1.0, 2.0 * halfWidth / footprint));
}

// Filtered irregular streaks in the polished surface. Long in U, short in V,
// with integer repeats at each section join. Do not seed from screen positions.
float cx_road_grain(vec2 p, vec2 fw) {
  vec2 phase = p * vec2(0.09817477, 0.01227185);
  float coarse = sin(13.0 * phase.y + sin(phase.x) - 0.66 * cos(7.0 * phase.y));
  float fine = sin(27.0 * phase.y - 1.7 * cos(phase.x * 2.0) + coarse);
  float brush = sin(77.0 * phase.y + sin(phase.x * 2.0) - 0.8 * cos(phase.y * 11.0));
  vec3 fade = 1.0 - smoothstep(vec3(0.8), vec3(2.8), fw.y * vec3(0.16, 0.33, 0.95));
  return dot(vec3(coarse, fine, brush), vec3(0.34, 0.42, 0.25) * fade)
         * (1.0 - smoothstep(4.0, 15.0, fw.x));
}

float cx_road_peak(float d) {
  return 1.0 / (1.0 + d * d);
}

// The second draw adds only the specular component. The reflection camera
// has the view orientation, with its eye mirrored about the nearest deck
// tangent. At a bank or a crest the fragment's own virtual eye will differ.
vec3 cx_road_reflections(float grain, float roughness) {
  vec3 p = v_charge.xyz;
  vec3 n = v_tc[4];
  if (((pu.stage[0].z >> 25) & 31u) == 20u) {
    // Use the flat span's actual normal, as in Mirror::consider.
    n = cross(dFdx(p), dFdy(p));
  }
  n *= inversesqrt(max(dot(n, n), 1.0e-12));
  vec3 reflected = reflect(p, n);
  vec3 delta = p - reflected - pu.texsize[6].xyz;
  vec2 slope = reflected.xy / max(-reflected.z, 0.001);
  vec4 projection = pu.texsize[5];
  vec2 uv = projection.zw + projection.xy * slope;
  // The reflected ray projects to a line segment in the capture. At
  // infinite distance it is at uv. At the receiver it is at uv + travel.
  float receiverZ = max(1.0, pu.texsize[6].z - p.z);
  vec2 travel = projection.xy * (delta.xy + slope * delta.z) / receiverZ;
  // Use the same view-space normal for direction and Fresnel, including
  // spans that share their vertex normals with the tunnel walls.
  float cosine = clamp(abs(dot(p, n)) * inversesqrt(max(dot(p, p), 1.0e-12)), 0.0, 1.0);
  float scatter = smoothstep(0.25, 1.0, roughness);
  float fresnel = mix(0.08, 1.0 - 0.80 * scatter, pow(1.0 - cosine, 5.0));

  // Gather along the brushed metal's roughness lobe. For each sample,
  // reproject its own depth onto the ray before computing its weight.
  // This avoids snapping the whole highlight to a different depth when
  // the ray crosses a gap between the rails or an edge of the skyline.
  vec2 axis = projection.xy * (n.xy + slope * n.z);
  axis *= inversesqrt(max(dot(axis, axis), 1.0e-6));
  // Calibrate the cone to Mute City's brushed steel at roughness 0.25.
  // Broaden both axes for rough surfaces using the existing mip chain.
  float radius = (0.023 + 0.025 * cosine) * (0.65 + 5.6 * roughness * roughness);
  uv += axis * (radius * 0.14 * grain);
  vec2 centre = uv + 0.5 * travel;
  vec2 extent = radius * axis + (dot(axis, travel) < 0.0 ? -0.5 : 0.5) * travel;
  // As the loop bends away, the same cone spans many more texels.
  // Filter between taps to avoid repeating the rails as a comb of lines.
  vec2 stepPixels = 0.1 * extent * vec2(textureSize(tex[6], 0));
  float lod = clamp(log2(max(1.0, 0.72 * length(stepPixels))) + 1.5 * scatter, 0.0, 3.0);
  vec3 sum = vec3(0.0);
  float weight = 0.0;
  for (int i = -10; i <= 10; i++) {
    vec2 sampleUV = centre + (float(i) * 0.1) * extent;
    vec4 c = textureLod(tex[6], sampleUV, lod);
    // Alpha holds sqrt(4 / view depth). Nearby lights travel less
    // distance from the rough surface and have a tighter footprint.
    float ratio = 0.25 * c.a * c.a * receiverZ;
    vec2 error = (sampleUV - uv) - travel * ratio;
    float width = radius * (1.0 - 0.55 * min(ratio, 1.0));
    float d2 = dot(error, error) / (width * width);
    float w = (1.0 - smoothstep(0.45, 1.0, d2)) / (1.0 + 4.0 * d2);
    w *= 1.0 - smoothstep(1.0, 1.12, ratio);
    sum += c.rgb * c.rgb * w;
    weight += w;
  }
  // Fade a partially hidden lobe so isolated bright taps stay dim.
  float coverage = radius / max(length(extent), 0.001);
  vec3 radiance = 4.0 * sum / max(weight, 5.0 * coverage);
  vec2 border = min(centre, 1.0 - centre);
  float cover = smoothstep(0.0, 0.05, min(border.x, border.y)) * smoothstep(0.0, 0.1, -reflected.z);
  if (cover < 1.0 && (pu.stage[0].z & (1u << 31)) != 0u) {
    // The distant panorama is in course space.
    vec3 sky = cx_sky(reflect(normalize(v_tc[6]), normalize(v_tc[5])), 3.0);
    radiance = mix(sky * sky, radiance, cover);
  } else if ((pu.stage[0].z & (1u << 31)) == 0u) {
    // No panorama for this venue. Avoid dragging a clamped border pixel
    // around the inside of a loop when the reflected ray leaves the view.
    radiance *= cover;
  }
  // At extreme bends the ray leaves the single captured view. Reduce
  // its contribution smoothly as the projected footprint becomes too sparse.
  float confidence = smoothstep(0.10, 0.40, coverage);
  return 255.0 * confidence * sqrt(radiance * fresnel) * (1.0 + 0.46 * grain);
}

vec3 cx_road_deck(vec3 colour, vec2 uv, vec2 p, vec2 fw) {
  // 25 openings between bright edge rails. Resolve the lengthwise webs even
  // when the transverse ribs have gone subpixel at the vanishing point.
  float x = mod(p.x - 26.5 + 4.5, 9.0) - 4.5;
  float y = mod(p.y, 16.0) - 8.0;
  float end = min(p.y, 512.0 - p.y);
  float side = min(p.x - 27.5, 250.5 - p.x);
  float slots = smoothstep(-fw.x, fw.x, side) * smoothstep(16.0 - fw.y, 16.0 + fw.y, end);
  vec2 detail = 1.0 - smoothstep(vec2(2.5, 3.5), vec2(7.5, 12.0), fw);
  float rib = cx_road_line(x, 1.08, fw.x);
  float bar = cx_road_line(y, 1.03, fw.y);
  float face = max(mix(0.24, rib, detail.x), mix(0.13, bar, detail.y));
  float light = cx_road_line(x + 0.87, 0.11, fw.x) * detail.x;
  light += cx_road_line(y + 0.84, 0.11, fw.y) * detail.y * (1.0 - rib);
  float shade = cx_road_line(x - 1.61, 0.87, fw.x) * detail.x;
  shade += cx_road_line(y - 1.89, 1.17, fw.y) * detail.y * (1.0 - rib);

  // The outside panels are polished, the middle of the deck is open grating.
  // Retain the GX lighting as an underlayer and recess the dark louvres.
  float grain = cx_road_grain(p, fw);
  bool mirror = (pu.stage[0].z & (1u << 30)) != 0u;
  float shoulder = smoothstep(1.1, 2.7, abs(uv.x - 4.0));
  float openGrid = slots * (1.0 - 0.90 * shoulder);
  vec3 steel = vec3(7.0, 11.0, 17.0) + colour * vec3(0.12, 0.13, 0.20);
  vec3 well = vec3(5.0, 9.0, 13.0) + colour * vec3(0.065, 0.067, 0.085);
  vec3 top = vec3(19.0, 27.0, 36.0) + colour * vec3(0.09, 0.09, 0.10);
  colour = mix(steel, mix(well, top, face), openGrid);
  float film = mix(0.54, 0.072 + 0.41 * face, openGrid);
  if (mirror) colour = cx_road_reflections(grain, 0.25) * (film + 0.57 * light * slots);
  colour *= 1.0 - 0.69 * min(shade, 1.0) * slots;
  if (!mirror) colour += vec3(70.0, 85.0, 102.0) * light * slots;

  // Polished stringers with a black gasket and inner filament. One straddles
  // the mirrored edge, the other flanks the narrow central maintenance plate.
  float rail = min(abs(p.x - 22.5), abs(p.x - 251.5));
  float trim = cx_road_line(rail, 0.45, fw.x) * detail.x;
  float core = min(abs(p.x - 24.5), (256.0 - p.x) * 0.5);
  float lens = cx_road_line(core, 0.72, fw.x) * detail.x;
  float gasket = cx_road_line(rail - 1.7, 0.72, fw.x) * detail.x;
  float joint = cx_road_line(end, 0.90, fw.y) * detail.y;
  float lip = cx_road_line(end - 1.55, 0.35, fw.y) * detail.y;
  colour *= 1.0 - 0.55 * joint - 0.42 * gasket - 0.31 * cx_road_line(p.x, 0.95, fw.x) * detail.x;
  if (!mirror) {
    colour += vec3(0.67, 0.83, 1.0) * (67.0 * trim + 27.0 * lip);
    colour += vec3(57.0, 86.0, 111.0) * lens;
  }
  return colour;
}

vec3 cx_road_kerb(vec3 colour, vec2 p, vec2 fw, float sheen, bool red) {
  // Both curbs use the same countersunk fastener rows and inlaid centre strip.
  float x = min(p.x, 64.0 - p.x);
  float detail = 1.0 - smoothstep(1.0, 4.0, fw.x);
  float groove = cx_road_line(x - 17.0, 0.65, fw.x);
  float lip = cx_road_line(x - 15.9, 0.35, fw.x);
  float metal = red ? 1.0 - smoothstep(16.0, 18.0, x) : 1.0;
  vec3 base = vec3(8.0, 11.0, 19.0) + colour * vec3(0.20, 0.20, 0.26);
  base += vec3(31.0, 3.0, 14.0) * sheen;
  float lamp = cx_road_line(x - 26.0, 1.3, fw.x);
  colour = mix(colour * vec3(1.0, 0.53, 0.39) + vec3(66.0, 6.0, 2.0) * lamp, base, metal);
  colour *= 1.0 - 0.42 * groove * detail;
  colour += vec3(0.87, 0.94, 1.0) * (81.0 * lip + 22.0 * metal * sheen) * detail;
  vec2 bolt = vec2(x - 7.5, (mod(p.y, 128.0) - 64.0) * 1.65);
  float r = length(bolt);
  float width = max(fw.x, fw.y * 1.65);
  float socket = cx_road_line(r, 1.28, width) + cx_road_line(r - 4.2, 0.45, width);
  float rim = cx_road_line(r - 3.35, 0.4, width);
  float close = 1.0 - smoothstep(1.8, 6.0, width);
  return colour * (1.0 - 0.63 * socket * close) + 69.0 * rim * close;
}

ivec3 cx_road(ivec3 rgb, uint kind) {
  vec3 t = v_tc[0];
  vec2 uv = t.xy / (t.z != 0.0 ? t.z : 1.0);
  vec2 size = kind == 1u ? vec2(256.0, 512.0) : (kind == 4u ? vec2(256.0) : vec2(64.0, 512.0));
  vec2 p = vec2(1.0 - abs(mod(uv.x, 2.0) - 1.0), fract(uv.y)) * size;
  vec2 fw = max(fwidth(uv) * size, vec2(0.01));
  vec3 normal = v_tc[5] * inversesqrt(max(dot(v_tc[5], v_tc[5]), 1e-14));
  vec3 ray = v_tc[6] * inversesqrt(max(dot(v_tc[6], v_tc[6]), 1e-14));
  float sheen = 1.0 - abs(dot(ray, normal));
  vec3 colour = vec3(rgb);
  if (kind == 1u) {
    colour = cx_road_deck(colour, uv, p, fw);
  } else if (kind == 2u || kind == 3u) {
    colour = cx_road_kerb(colour, p, fw, sheen, kind == 3u);
  } else if (kind == 4u) {
    // Keep the underside's diagonal braces and central hub intact.
    float edge = min(p.y, 256.0 - p.y);
    float joint = min(abs(edge - 8.5), abs(edge - 120.0));
    float fade = 1.0 - smoothstep(1.0, 5.0, fw.y);
    colour *= vec3(0.52, 0.59, 0.73) * (1.0 - 0.37 * cx_road_line(joint, 0.55, fw.y) * fade);
    colour += (25.0 + 34.0 * sheen) * cx_road_line(joint - 1.35, 0.30, fw.y) * fade;
  }
  return ivec3(round(clamp(colour, 0.0, 255.0)));
}
