// F-ZERO CX. The optional model uses glTF material inputs in the GX vertex stream.
// Both backends keep the ordinary GX depth, fog, alpha and blending path after this stage.
ivec4 cx_halo(vec2 uv, float facing, float drive, float boost, float surge, float phase) {
  // The lens catches the full discharge looking down the barrels. From the side
  // leave the individual plumes visible, and from the front lose the flare.
  float view = smoothstep(0.10, 0.48, facing) * (0.18 + 0.82 * smoothstep(0.40, 0.92, facing));
  float gain = view * smoothstep(0.025, 0.68, drive) * (0.72 + 0.34 * drive);
  vec2 p = uv / (0.74 + 0.26 * drive + 0.17 * boost + 0.14 * surge);
  float r2 = dot(p, p);
  vec3 ice = mix(vec3(0.26, 0.52, 1.0), vec3(0.54, 0.32, 1.0), boost);
  ice = mix(ice, vec3(0.43, 1.0, 0.83), surge);
  // Soften the white centre into a blue corona. Irregular radial shafts follow
  // the burner clock without spinning the flare or introducing frame noise.
  float angle = atan(p.y, p.x + 0.00001);
  float shaft = sin(17.0 * angle + 0.5 * sin(phase)) + sin(31.0 * angle + 0.4 * cos(phase));
  float radial = r2 * (1.0 + (0.051 - 0.033 * surge) * shaft) / (1.0 + 0.45 * max(-p.y, 0.0));
  vec3 light = vec3(2.35, 2.57, 2.9) * exp2(-16.0 * radial);
  light += ice * (1.18 * exp2(-8.5 * radial) + 0.26 * exp2(-3.9 * r2));
  // Thin diffraction spikes and a longer horizontal flare.
  vec2 diagonal = vec2(p.x + p.y, p.x - p.y);
  float rays = dot(exp2(-260.0 * diagonal * diagonal), vec2(0.24));
  rays += 0.13 * exp2(-415.0 * p.x * p.x);
  float streak = 0.40 * exp2(-950.0 * p.y * p.y) + 0.17 * exp2(-95.0 * p.y * p.y);
  light += mix(ice, vec3(1.0), 0.45) * (streak + rays) * exp2(-3.3 * r2) * (1.0 + 0.06 * sin(phase)) * (1.0 - 0.67 * surge);
  vec3 shoulder = max(light - 0.65, 0.0);
  light = min(light, vec3(0.65)) + 0.35 * (1.0 - exp(-shoulder / 0.35));
  light *= gain * (1.0 - smoothstep(0.65, 1.0, dot(uv, uv)));
  // Zero alpha makes the flare additive over the premultiplied jet pass.
  return ivec4(round(clamp(light, 0.0, 1.0) * (255.0 * pu.efb.w)), 0);
}

ivec4 cx_exhaust() {
  vec3 ray = normalize(v_tc[1]);
  float drive = v_tc[2].x, boost = v_tc[2].y, len = v_tc[2].z, phase = v_tc[3].x;
  // Short ignition flashes stay below 0.5. Boost and the strongest launches
  // wash the blue into the original machine's green-white burner colour.
  float surge = smoothstep(0.5, 1.0, boost);
  if (v_tc[3].y > 0.5) return cx_halo(v_tc[0].xy, ray.z, drive, boost, surge, phase);
  // Point on the eye ray nearest this aperture. Clip the integration interval to a
  // narrow cylinder, so even a side view samples the hot centre of the plume.
  vec3 q = v_tc[0] - ray * dot(v_tc[0], ray);
  float a = max(dot(ray.xy, ray.xy), 1.0e-7);
  float axis = -dot(q.xy, ray.xy) / a;
  vec2 nearest = q.xy + axis * ray.xy;
  float span = sqrt(max(0.0, (0.155 * 0.155 - dot(nearest, nearest)) / a));
  float dz = abs(ray.z) > 1.0e-6 ? ray.z : 1.0e-6;
  vec2 ends = (vec2(0.0, len) - q.z) / dz;
  float lo = max(axis - span, min(ends.x, ends.y));
  float hi = min(axis + span, max(ends.x, ends.y));
  vec2 density = vec2(0.0);
  if (hi > lo) {
    float stepSize = (hi - lo) / 10.0;
    for (int i = 0; i < 10; ++i) {
      vec3 p = q + ray * (lo + (float(i) + 0.5) * stepSize);
      float s = p.z / len;
      // Stationary shock cells with a smaller, travelling ripple and a wispy tail.
      float cell = 0.5 + 0.5 * cos(25.0 * s - 0.32 * sin(phase));
      vec2 wave = sin(vec2(31.0, 49.0) * s - vec2(2.0, 3.0) * phase);
      p.xy += (0.009 + 0.009 * boost) * s * wave;
      float radius = (0.048 + 0.019 * drive) * (1.0 - 0.50 * s) * (1.0 - 0.21 * cell + 0.055 * wave.y);
      float r2 = dot(p.xy, p.xy) / (radius * radius);
      float falloff = (1.0 - 0.62 * s) * (1.0 - smoothstep(0.60, 1.0, s));
      density += exp2(-vec2(2.7, 0.78) * r2) * vec2(0.55 + cell, 0.95 + 0.05 * wave.x) * falloff;
    }
    // Limit the optical depth looking straight down the four jets.
    density = 1.0 - exp2(-density * stepSize * vec2(22.0, 10.5));
  }
  vec3 sheath = mix(vec3(0.015, 0.34, 1.0), vec3(0.30, 0.09, 1.0), boost);
  vec3 core = mix(vec3(0.42, 0.85, 1.0), vec3(0.74, 0.94, 1.0), boost);
  sheath = mix(sheath, vec3(0.15, 0.72, 0.76), surge);
  core = mix(core, vec3(0.91, 1.0, 0.97), surge);
  float brightness = drive * (0.9 + 0.1 * boost);
  vec3 light = brightness * (sheath * density.y + core * density.x);
  // Local bloom and a narrow horizontal glint stay centred on the physical rim.
  float r2 = dot(q, q);
  float bloom = exp2(-145.0 * r2);
  float glint = exp2(-85.0 * r2 - 6900.0 * q.y * q.y) * max(0.0, ray.z);
  light += brightness * (0.36 * bloom * sheath + 0.23 * glint * core);
  float opacity = brightness * (0.50 * density.y + 0.38 * density.x);
  return ivec4(round(clamp(vec4(light, opacity), 0.0, 1.0) * (255.0 * pu.efb.w)));
}

// Orange light wraps over the hull. A curved leading edge reaches the centre
// first, followed by a wider amber wake. Keep the paint visible under the glow.
ivec3 cx_recharge(ivec3 color) {
  float d = v_charge.y + 0.28 * v_charge.x * v_charge.x;
  float edge = v_charge.z * v_charge.z;
  float hot = exp2(-95.0 * d * d);
  float wave = exp2(-6.0 * d * d);
  float wake = exp2(-2.2 * (d + 0.47) * (d + 0.47));
  float echo = exp2(-180.0 * (d + 0.36) * (d + 0.36));
  vec3 base = vec3(color) / 255.0;
  float shine = dot(base, vec3(0.23, 0.67, 0.10));
  vec3 amber = vec3(1.0, 0.27, 0.012);
  float glow = 0.15 + 0.64 * edge + 0.63 * wave + 0.42 * wake;
  vec3 light = amber * glow + vec3(1.0, 0.59, 0.20) * (hot + 0.31 * echo) * (0.62 + edge + shine);
  light += vec3(1.0, 0.55, 0.09) * wave * (edge + shine);
  vec3 lit = base * (1.0 - 0.63 * min(glow, 1.0)) + light;
  return ivec3(round(255.0 * clamp(mix(base, lit, v_charge.w), 0.0, 1.0)));
}

// Reuse the pit effect's original quads and flickering orange K0 colour.
// The travelling lights use source-alpha addition, the other layers are additive.
ivec4 cx_recharge_particle(uint layer) {
  vec2 p = v_tc[0].xy * 2.0 - 1.0;
  float rr = dot(p, p);
  float r = sqrt(rr);
  vec3 tint = vec3(pu.konst[0].rgb);
  vec3 light;
  float alpha = 1.0;
  if (layer == 1u) {
    float wash = (0.50 + 0.26 * exp2(-5.0 * rr)) * (1.0 - smoothstep(0.35, 1.0, r));
    light = tint * wash;
  } else if (layer == 2u) {
    // Keep the GX radius and filter the filament as each ring turns edge-on.
    float d = r - 0.70;
    float width = max(0.011, 0.65 * fwidth(r));
    float core = exp2(-d*d / (width*width)) * (0.011 / width);
    float halo = 0.49 * exp2(-145.0*d*d) + 0.22 * exp2(-780.0*d*d);
    float rim = exp2(-18000.0 * (d + 0.044) * (d + 0.044));
    vec3 hot = vec3(tint.r, 1.5 * tint.g + 0.16 * tint.r, 0.24 * tint.r);
    light = tint * halo + hot * (0.77 * core + 0.16 * rim * (0.011 / width));
  } else {
    float spot = exp2(-155.0 * rr);
    float glint = exp2(-18.0 * rr - 2900.0 * p.y*p.y);
    alpha = min(1.0, 0.46 * exp2(-8.0 * rr) + 0.48 * exp2(-44.0 * rr) + 0.55 * spot + 0.6 * glint);
    light = tint + vec3(0.0, 0.25, 0.32) * tint.r * (spot + 0.48 * glint);
  }
  return ivec4(round(clamp(vec4(light, alpha * 255.0), 0.0, 255.0)));
}

// The AX steering hub, two strafe levers and stationary console
// have no texture maps. U identifies a lamp or a lens radius. All reflections
// are evaluated from the current view-space normals and venue lighting.
float cx_grain(vec3 pos) {
  vec3 q = fract(floor(pos) * vec3(0.1031,0.1030,0.0973));
  q += dot(q,q.yzx+33.33);
  return fract((q.x+q.y)*q.z)-0.5;
}

// Shallow, irregular dimples cast into the two palm rests. Work in the tilted
// spindle plane and fade the relief as the bumps get smaller than two pixels.
vec3 cx_pebble(vec3 local, float pixel) {
  vec2 p = vec2(local.x,local.y-0.435*local.z)*515.0;
  vec2 cell = floor(p);
  vec2 d = fract(p)-0.5;
  vec2 nearest = vec2(2.0);
  float first = 8.0, second = 8.0;
  for (int j=-1; j<=1; ++j) {
    for (int i=-1; i<=1; ++i) {
      vec2 k = vec2(i,j);
      vec3 q = fract((cell+k).xyx*vec3(0.1031,0.1030,0.0973));
      q += dot(q,q.yzx+33.33);
      vec2 offset = fract((q.xx+q.yz)*q.zy)-0.5;
      vec2 delta = d-k-0.65*offset;
      float d2 = dot(delta,delta);
      if (d2 < first) {
        second = first;
        first = d2;
        nearest = delta;
      } else {
        second = min(second,d2);
      }
    }
  }
  float crease = 1.0-smoothstep(0.0,0.23,second-first);
  return vec3(nearest*(1.0-crease),crease)*(1.0-smoothstep(0.00068,0.0016,pixel));
}

// Courses without a deck mirror use a linear, mipmapped copy of the race
// view, taken before the instruments. The outer sectors extend the light
// at the edges of the camera into the side windows. The coaming blocks
// most of the road bounce and shadows the far side of the panel.
void cx_course_light(vec3 n, vec3 r, vec3 position, float rough, inout vec3 light, inout vec3 venue,
                     inout vec3 incident, inout vec3 spec) {
  vec4 proj = pu.texsize[5];
  vec3 average = vec3(0.0);
  for (int j=0; j<3; ++j) {
    float row = j == 0 ? 0.16 : (j == 1 ? 0.475 : 0.76);
    for (int i=0; i<4; ++i) {
      vec2 uv = vec2(0.11+0.26*float(i),row);
      vec4 bank = textureLod(tex[6],uv,j == 1 ? 6.55 : 6.95);
      vec3 dir = normalize(vec3((uv-proj.zw)/proj.xy,-1.0));
      vec3 side = normalize(vec3(dir.xy,0.0));
      float wrap = (i == 0 || i == 3) ? 0.65 : 0.0;
      dir = normalize(mix(dir,side,wrap));
      float exposure = mix(0.36,1.0,smoothstep(-0.25,0.22,dir.x*position.x));
      exposure *= j == 2 ? 0.24 : 1.0;
      // The alpha channel measures bright coverage. A small lamp can
      // produce a sharper highlight than a whole sunlit wall.
      vec3 power = bank.rgb*exposure/(0.30+0.80*bank.a);
      average += power;
      float cosine = clamp(dot(n,dir)*0.82+0.18,0.0,1.0);
      incident += power*(0.12+0.72*cosine);
      float d = min(1.0,dot(r,dir));
      spec += power*exp2((d-1.0)/(0.055+0.27*rough))*2.35;
    }
  }
  // Match the broad fill to the venue and attenuate the key under cover.
  vec3 ambient = vec3(pu.konst[2].rgb)/255.0;
  float cover = pu.konst[2].a != 0 ? 0.12 : 1.0;
  float open = smoothstep(0.06,1.6,dot(average,vec3(0.30,0.53,0.17)));
  light = v_tc[7]*(0.39+0.61*open)*cover;
  venue = (0.25*venue+0.82*ambient)*cover + 0.55*average/(1.0+average);
  incident *= 1.0/(1.0+0.34*max(incident.r,max(incident.g,incident.b)));

  // Follow the reflected ray on polished surfaces. At grazing angles a
  // rough cone still catches the edge of a passing lamp. Soften it as the
  // centre leaves the camera, then fall back to the broad sectors above.
  vec2 slope = proj.xy*r.xy;
  float extent = max(abs(slope.x),abs(slope.y));
  vec2 uv = slope/max(0.001,max(-r.z,2.0*extent));
  vec3 ray = normalize(vec3(uv/proj.xy,-1.0));
  float miss = max(0.0,1.0-dot(r,ray));
  float visibility = exp2(-miss/(0.045+0.20*rough*rough));
  float lod = 0.7+5.0*rough+min(3.0,16.0*miss);
  spec += visibility*textureLod(tex[6],proj.zw+uv,lod).rgb*4.2;
}

// The GX mirror pass stores the actual shaded city, luminous signs and sky.
// It is in camera space. Approximate the distant illumination by integrating
// six broad sectors, then sample the narrower reflected cone separately.
vec3 cx_city_radiance(vec2 uv, float lod) {
  vec3 c = textureLod(tex[6],uv,lod).rgb;
  return 4.0*c*c;
}

void cx_city_light(vec3 n, vec3 r, vec3 position, float rough, inout vec3 incident, inout vec3 spec) {
  vec4 proj = pu.texsize[5];
  for (int j=0; j<2; ++j) {
    for (int i=0; i<3; ++i) {
      vec2 uv = vec2(0.13+float(i)*0.37,0.28+float(j)*0.31);
      vec3 dir = normalize(vec3((uv-proj.zw)/proj.xy,-1.0));
      vec3 light = cx_city_radiance(uv,7.3);
      float cosine = clamp(dot(n,dir)*0.74+0.26,0.0,1.0);
      incident += light*cosine*0.78;
      float d = max(0.0,dot(r,dir));
      spec += light*d*d*d*d*0.85;
    }
  }
  // The road capture is below the driver. Reproject the glossy sample
  // using its stored inverse depth so near lights line up with the cockpit.
  vec2 slope = r.xy/max(-r.z,0.001);
  vec2 uv = proj.zw+proj.xy*slope;
  float lod = 1.25+5.0*rough;
  float depth = textureLod(tex[6],clamp(uv,0.0,1.0),lod).a;
  vec3 offset = position-pu.texsize[6].xyz;
  uv += proj.xy*(offset.xy+slope*offset.z)*(0.25*depth*depth);
  vec2 edge = min(uv,1.0-uv);
  float mask = smoothstep(0.0,0.11,min(edge.x,edge.y))*smoothstep(0.0,0.15,-r.z);
  spec += mask*cx_city_radiance(clamp(uv,0.0,1.0),lod)*3.25;
}

void cx_window_light(vec3 n, vec3 r, float rough, inout vec3 incident, inout vec3 spec) {
  // The wide, close galleries continue to light the sides and roof as
  // their images pass beyond the mirror camera. Use the mean window
  // colour of cx_city_glass and the projected area of each bank.
  for (int i=0; i<2; ++i) {
    vec4 bank = pu.texsize[2+i];
    vec3 dir = bank.xyz*inversesqrt(max(dot(bank.xyz,bank.xyz),1e-10));
    vec3 light = vec3(0.59,0.79,1.0)*bank.w/(0.18+bank.w);
    incident += light*(0.14+max(0.0,dot(n,dir)));
    float d = min(1.0,dot(r,dir));
    spec += light*(0.1+3.0*exp2((d-1.0)/(0.075+0.21*rough)));
  }
}

// The game integrates each finite tube over the neighbouring track spans.
// Its long axis broadens only the along-rail highlight. Individual amber
// lamps keep their direction, colour and distance falloff on both sides.
void cx_verge_light(vec3 n, vec3 r, vec3 position, float rough, inout vec3 incident, inout vec3 spec) {
  float spread = 0.0025+0.17*rough*rough;
  for (int i=0; i<10; ++i) {
    vec4 source = uintBitsToFloat(pu.stage[1+i]);
    if (source.w < 0.00001) continue;
    vec3 dir = source.xyz*inversesqrt(max(dot(source.xyz,source.xyz),1e-12));
    // The cockpit sill shades the opposite wall, particularly the lower row.
    float nearSide = smoothstep(-0.33,0.34,position.x*dir.x);
    float open = mix(i < 2 ? 0.32 : 0.11,1.0,nearSide);
    float nl = max(0.0,dot(n,dir));
    float lobe;
    vec3 light;
    if (i < 4) {
      vec3 axis = uintBitsToFloat(pu.stage[11+i]).xyz;
      axis *= inversesqrt(max(dot(axis,axis),1e-12));
      vec3 normal = cross(axis,dir);
      normal *= inversesqrt(max(dot(normal,normal),1e-8));
      float plane = dot(r,normal);
      float facing = max(0.0,dot(r,dir));
      lobe = facing*exp2(-plane*plane/spread);
      light = (i<2 ? vec3(1.0,0.018,0.39) : vec3(1.0,0.009,0.045))*source.w*open*6.2;
    } else {
      lobe = exp2((min(1.0,dot(r,dir))-1.0)/(spread+0.016));
      light = vec3(1.0,0.41,0.083)*source.w*open*43.0;
    }
    incident += light*(0.11+0.89*nl);
    spec += light*(0.16*nl+4.4*lobe);
  }
}

// Both energy gauges use the same level and change palette together.
float cx_energy() {
  return float(pu.regs[0].b)*0.001;
}

vec3 cx_energy_colour(int slot) {
  const vec3 spectrum[7] = vec3[7](vec3(1.0,0.045,0.01),vec3(1.0,0.31,0.015),
    vec3(1.0,0.83,0.005),vec3(0.04,0.95,0.015),vec3(0.0,0.94,0.62),
    vec3(0.025,0.29,1.0),vec3(1.0,0.027,0.74));
  return pu.konst[0].r != 0 ? spectrum[slot] : vec3(1.0,0.012,0.006);
}

// Both the lens and its spill use the same live lamp intensity. Slots count
// from the bottom. Each speed slot represents a complete 200 km/h.
vec3 cx_arc_lamp(bool speed, int slot) {
  if (speed)
    return vec3(0.0,0.78,1.0)*step(float((slot+1)*200),float(pu.regs[1].a));
  return cx_energy_colour(slot)*clamp(cx_energy()*7.0-float(slot),0.0,1.0);
}

vec3 cx_energy_ramp(float u) {
  float band = clamp(u*7.0-0.5,0.0,6.0);
  int i = int(band);
  return mix(cx_energy_colour(i),cx_energy_colour(min(i+1,6)),fract(band));
}

// A continuous fill, with a bright leading edge and three dark quarter marks.
// The unlit part stays visible even when the tank is nearly empty.
vec3 cx_energy_bar(float u, float y) {
  float pixel = max(fwidth(u),0.001);
  float level = cx_energy();
  float fill = smoothstep(-0.5*pixel,0.5*pixel,level-u);
  float tip = 1.0-smoothstep(0.010,0.010+pixel,abs(level-u));
  float tick = abs(u-0.25*clamp(round(4.0*u),1.0,3.0));
  float mark = 1.0-smoothstep(0.002,0.002+pixel,tick);
  float core = exp2(-0.034*y*y);
  vec3 lit = cx_energy_ramp(u)*(0.86+0.52*core)+0.04*core;
  vec3 dark = vec3(0.006,0.010,0.018)*(1.0+0.6*core+1.6*mark);
  return mix(dark,lit*(1.0-0.70*mark)+vec3(0.82)*tip,fill);
}

// Evaluate the glow on the surrounding 3D surfaces, in the same local
// coordinates as cockpit_hub.py. Steering and head movement carry it along.
float cx_slot_distance2(vec2 point, int slot) {
  float angle = radians(10.4)*float(3-slot);
  vec2 axis = vec2(cos(angle),sin(angle));
  float end = clamp(dot(point,axis),81.0,107.0);
  vec2 d = point-end*axis;
  return dot(d,d);
}

// Inside the smoked sapphire canopy. The centre stays nearly clear while
// the angled sides catch reflected light. Both folds are part of the glass.
ivec4 cx_windscreen() {
  vec3 eye = normalize(v_tc[4]);
  vec3 n = normalize(v_tc[1]);
  vec3 r = reflect(-eye,n);
  float lateral = smoothstep(0.10,0.68,abs(eye.x));
  float sky = smoothstep(0.15,0.62,-eye.y);
  float periphery = max(lateral,sky);
  float grazing = 1.0-clamp(abs(dot(n,eye)),0.0,1.0);
  float u = abs(v_tc[0].x)-1.0;
  float side = smoothstep(-0.02,0.05,u);
  float tint = v_c0.a*(0.17+0.38*sky+0.27*lateral+0.56*side+0.46*grazing*grazing*periphery);

  // The change in rake picks up a fine, intermittent highlight. Filter it
  // across a pixel and let it disappear towards the driver's line of sight.
  float width = max(0.006,1.15*fwidth(u));
  float fold = exp2(-u*u/(width*width))+0.23*exp2(-230.0*u*u);
  float key = max(0.0,dot(r,normalize(v_tc[6])));
  float glint = fold*lateral*(0.036+0.08*key)+periphery*0.075*pow(key,48.0);
  vec3 light = mix(vec3(0.68,0.89,1.0),v_tc[7],0.25);
  float alpha = tint+glint;
  vec3 colour = tint*v_c0.rgb+glint*light;
  if (pu.konst[1].y != 0) {
    vec2 slope = -eye.xy/max(eye.z,0.01);
    vec2 coord = vec2(0.5+slope.x/3.2,(0.65-slope.y)/1.15);
    vec2 border = min(coord,1.0-coord);
    float mask = smoothstep(0.0,0.09,min(border.x,border.y))*smoothstep(0.19,0.56,abs(eye.x));
    // Soften the thin reflected type without losing the live LED colours.
    vec2 d = pu.texsize[5].xy*1.14;
    vec3 dash = 0.32*textureLod(tex[5],coord,0.0).rgb +
                0.17*(textureLod(tex[5],coord+d,0.0).rgb+textureLod(tex[5],coord-d,0.0).rgb+
                      textureLod(tex[5],coord+vec2(d.x,-d.y),0.0).rgb+
                      textureLod(tex[5],coord+vec2(-d.x,d.y),0.0).rgb);
    float fresnel = 0.042+0.18*pow(grazing,5.0);
    vec3 ghost = dash*(0.34+0.66*dash)*(3.45*fresnel*mask)*vec3(0.79,0.95,1.0);
    colour += ghost;
    alpha = max(alpha,max(max(colour.r,colour.g),colour.b));
  }
  colour /= max(alpha,0.001);
  float power = float(pu.regs[0].r)*0.001;
  if (power > 0.0) {
    // The glass UV runs from the roof to the nose. A bright reflection
    // climbs the two folds, spreading into the blue side panes as it passes.
    float age = 1.0-float(pu.regs[0].g)*0.001;
    float along = 1.0-v_tc[0].y;
    float d = along-1.42*age+0.07*max(u,0.0);
    float crest = exp2(-42.0*d*d);
    float sides = smoothstep(0.13,0.78,abs(eye.x));
    float glow = power*(sides*sides*(0.095+0.32*crest)+fold*lateral*(0.06+0.26*crest));
    vec3 reflection = mix(vec3(0.08,0.46,1.0),vec3(0.25,1.0,0.90),crest);
    float opacity = min(alpha,0.23);
    colour = (opacity*colour+glow*reflection)/max(opacity+glow,0.001);
    return ivec4(round(vec4(colour,min(opacity+glow,0.50))*255.0));
  }
  return ivec4(round(vec4(colour,min(alpha,0.23))*255.0));
}

vec3 cx_livery(vec3 base, int variant) {
  // The same four liveries as the GX selector. Only change the blue part of the paint,
  // preserving its wear, silver chips, the gold band, stripes, decals and light colours.
  if (variant != 0) {
    float blue = max(0.0, base.b - max(base.r, base.g));
    vec3 paint = variant == 1 ? vec3(0.91, 0.015, 0.012) :
                 variant == 2 ? vec3(0.026, 0.58, 0.014) : vec3(0.043, 0.045, 0.053);
    base = mix(base, vec3(base.r) + blue * paint, smoothstep(0.05, 0.5, blue / max(0.001, base.b)));
  }
  return base;
}

ivec4 cx_cockpit() {
  vec2 uv = v_tc[0].xy;
  bool wheel = uv.y > 0.25;
  bool twist = pu.konst[0].g != 0;
  bool ready = pu.regs[1].r != 0;
  int phase = pu.regs[0].a;
  // Surface IDs match extras.cxSurface in cockpit_model.py.
  int id = int(v_tc[5].z+0.5);
  const int shell=1, alloy=2, glass=3, rubber=4, grip=5, paddle=6, dome=7,
            energy=8, carbon=9, titanium=10, panelLight=12,
            speed=13, recess=14, legend=15, windscreen=16, fairing=17, deck=18,
            bodyPaint=19, inlay=20;
  if (id == windscreen) return cx_windscreen();
  vec3 local = v_charge.xyz;
  bool mirrored = pu.konst[1].z != 0;
  vec3 position = mirrored ? local : -v_tc[4];
  vec3 view = normalize(mirrored ? reflect(v_tc[4],normalize(pu.texsize[4].xyz)) : v_tc[4]);
  vec3 n = normalize(v_tc[1]);
  if (dot(n,view) < 0.0) n = -n;
  float pixel = length(fwidth(local));
  float grain = cx_grain(local*1440.0)*(1.0-smoothstep(0.0011,0.0026,pixel));
  vec3 base = v_c0.rgb*v_c0.rgb;
  float metal = v_tc[5].x, rough = v_tc[5].y, coat = v_tc[0].z;
  float weave = 0.0;
  float crease = 0.0;
  if (id == carbon) {
    // Two-over-two twill. Alternate the direction of the exposed carbon
    // bundles at each crossing and soften the strands below one pixel.
    vec2 p = vec2(local.x,local.y-0.36*local.z)*440.0;
    float visible = 1.0-smoothstep(0.45,1.14,pixel*440.0);
    bool over = mod(floor(p.x)-floor(p.y),4.0) < 2.0;
    float thread = over ? p.x : p.y;
    weave = ((over ? 0.26 : -0.22) - 0.19*cos(6.2831853*thread))*visible;
    float strand = cos(18.849556*thread)*(1.0-smoothstep(0.18,0.52,pixel*440.0));
    weave = 1.23*weave+0.13*strand;
    base *= 1.0+weave+0.20*grain;
    n = normalize(n+vec3(over ? vec2(weave,0.0) : vec2(0.0,weave),0.0)*0.064);
  } else if (id == grip) {
    vec2 pebble = vec2(grain,cx_grain(local.zyx*1370.0));
    // The lip rolls down on one side of the finger cut and up on the other.
    float lip = uv.x*smoothstep(0.69,1.0,abs(uv.x));
    n = normalize(n+vec3(pebble,0.0)*0.068+v_tc[3]*(0.60*lip));
    base *= 1.0+grain*0.30;
    vec3 pores = cx_pebble(local,pixel);
    n = normalize(n+0.28*(v_tc[2]*pores.x-v_tc[3]*pores.y));
    crease = pores.z;
  } else if (id == alloy || id == titanium) {
    float tool = 0.043*sin(3640.0*(local.y+0.3*local.z))*(1.0-smoothstep(0.001,0.002,pixel));
    base *= 1.0+grain*0.09+tool;
  }

  vec3 r = reflect(-view,n);
  float rim = pow(1.0-clamp(dot(view,n),0.0,1.0),3.0);
  vec3 key = normalize(v_tc[6]);
  vec3 light = mix(vec3(1.0),v_tc[7],0.57);
  vec3 venue = mix(vec3(0.74,0.80,1.0),vec3(pu.regs[2].rgb)/255.0,0.36);
  // Sky fill and the venue key keep unlit materials readable. Local
  // illumination comes from the current view, never from a distance clock.
  float sky = clamp(0.48+0.5*n.y,0.0,1.0);
  float sun = max(0.0,dot(n,key));
  float glint = exp2((min(dot(r,key),1.0)-1.0)*5.0/(0.018+0.38*rough*rough));
  vec3 incident = vec3(0.0), reflected = vec3(0.0);
  if (pu.konst[1].x == 1)
    cx_city_light(n,r,position,rough,incident,reflected);
  else if (pu.konst[1].x == 2)
    cx_course_light(n,r,position,rough,light,venue,incident,reflected);
  if (pu.konst[1].w != 0)
    cx_window_light(n,r,rough,incident,reflected);
  if (twist)
    cx_verge_light(n,r,position,rough,incident,reflected);
  vec3 diffuse = vec3(0.075,0.089,0.12)+venue*(0.10+0.53*sky)+light*sun*0.77+incident;
  vec3 env = venue*(0.043+0.26*max(r.y,0.0)+0.40*rim)+light*(5.0*glint+0.12*sun*sun)+reflected;
  vec3 reflectance = mix(vec3(0.022),base,metal)+vec3(0.045*coat+0.15*rim);
  vec3 colour = base*diffuse*(1.0-0.56*metal)+env*reflectance*(1.0-rough)*(0.26+0.74*sky);

  // Undo the hub pivot before projecting back into the modelling coordinates.
  vec3 rest = wheel ? local-vec3(0.0,0.13560345,0.312) : local;
  vec2 point = vec2(abs(rest.x),-rest.y)*(-696.0/rest.z);
  point.y += wheel ? -302.5 : 524.5;
  // Undo the left fascia's rake in cockpit_console.py.
  float railY = point.y-747.0+0.14*(598.0-point.x);
  if (id == energy && !wheel) {
    colour = cx_energy_bar(uv.x,railY);
  } else if (id == energy || id == speed) {
    int slot = clamp(int(uv.x*25.6+0.5)-1,0,6);
    vec3 lamp = cx_arc_lamp(id == speed,slot);
    float core = exp2(-0.15*cx_slot_distance2(point,slot));
    float intensity = max(lamp.r,max(lamp.g,lamp.b));
    colour = vec3(0.003,0.005,0.013)+lamp*(1.0+0.48*core)+0.085*core*intensity+0.012*env;
  } else if (id == dome) {
    float radius = clamp(uv.x*3.2,0.0,1.0);
    float core = 1.0-radius*radius;
    vec3 lens = ready ? vec3(0.0,0.84,1.92) : vec3(0.001,0.011,0.30);
    colour = vec3(0.001,0.004,0.062)+lens*core*core+vec3(0.044,0.32,0.24)*pow(core,8.0)*float(ready);
    colour += env*(0.065+0.16*rim)+light*glint*0.52;
  } else if (id == panelLight) {
    colour = vec3(0.007,1.27,0.18);
  } else if (id == legend) {
    colour = base*(0.81+0.15*sky)+incident*0.11;
  } else if (id == fairing) {
    vec3 paint = cx_livery(base,pu.konst[0].b);
    float crest = smoothstep(0.775,0.87,uv.x);
    colour = paint*(0.12+0.87*diffuse+0.18*grain);
    colour += env*(0.039+0.14*rim);
    colour *= 0.30+0.70*crest;
  } else if (id == bodyPaint || id == inlay) {
    // The diffuse pigment follows the hull selector. Dielectric highlights
    // stay neutral and pick up the venue, including the reflected dash pass.
    vec3 paint = vec3(pu.konst[3].rgb)/255.0;
    vec3 pigment = id == bodyPaint ? paint*paint*base : base;
    colour = pigment*(0.14+0.91*diffuse)*(1.0+grain*0.095);
    colour += env*(0.013+0.021*coat+0.085*rim)*(1.0-0.65*rough);
  } else if (id == deck) {
    colour = base*(0.18+diffuse)*(0.86+0.23*grain)+env*(0.011+0.038*rim);
    colour *= 0.36+0.64*smoothstep(0.13,0.21,abs(local.x));
  } else if (id == glass) {
    colour = base*vec3(0.4,1.1,0.7)+min(0.0030*env,vec3(0.009));
  } else if (id == rubber || id == recess) {
    colour = base*(0.19+0.46*diffuse)+0.0009*env;
  } else if (id == grip) {
    colour = base*(0.19+0.73*diffuse)*(1.0+grain*0.33);
    colour += (0.024*sky+0.026*rim)*env*(1.0+grain*0.70);
    colour *= 1.0-0.57*crease;
  } else if (id == carbon) {
    colour = base*diffuse+env*(0.016+0.022*sky+0.035*rim)*(1.0+weave);
  } else if (id == shell) {
    colour += env*(0.012+0.060*rim);
  } else if (id == paddle) {
    colour = base*(0.13+0.78*diffuse)+env*(0.05+0.09*rim);
    colour *= 0.43+0.57*smoothstep(0.05,0.098,abs(local.x));
  } else if (id == alloy || id == titanium) {
    colour += base*(0.22*sky+0.08)+env*0.056;
  }

  if (wheel && (id == shell || id == titanium || id == alloy)) {
    vec3 delta = local-vec3(0.0,0.009,0.021);
    float spill = exp2(-1850.0*dot(delta,delta));
    vec3 thumb = local-vec3(0.074,0.015,0.0);
    spill += 0.56*exp2(-7000.0*dot(thumb,thumb));
    colour += vec3(0.012,0.50,1.0)*spill*(ready ? 0.17 : 0.016);
  } else if (!wheel && id != glass && id != panelLight && id != energy) {
    bool nearby = (local.x < 0.0 ? pu.regs[3].b : pu.regs[3].a) != 0;
    if (nearby) colour += vec3(1.0,0.38,0.055)*0.12*smoothstep(0.27,0.38,abs(local.x))*sky;
    float turn = float(pu.regs[3].r)*0.000366519;
    vec2 gripPos = mat2(cos(turn),sin(turn),-sin(turn),cos(turn))*(local.xy-vec2(0,-0.16));
    vec2 shadow = vec2(abs(gripPos.x+0.025*key.x)-0.117,max(0.0,abs(gripPos.y+0.028)-0.068));
    colour *= 1.0-0.72*exp2(-400.0*dot(shadow,shadow));
  }
  if (!wheel && rest.x < 0.0 && point.x > 505.0 && abs(railY)<28.0 && id != energy) {
    // Soft light from just the filled portion on the lip and metal surround.
    float x = 666.0-point.x+0.62*railY;
    float end = 136.0*cx_energy();
    float dx = x-clamp(x,0.0,end);
    float dy = max(0.0,abs(railY)-7.0);
    colour += cx_energy_ramp(min(x,end)/136.0)*0.14*min(end/6.0,1.0)*exp2(-0.026*(dx*dx+dy*dy));
  }
  if (!wheel && point.x > 382.0 && point.x < 538.0 && abs(point.y-729.0)<28.0) {
    // The dash has five short green segments on the left and four on the right.
    float x = 750.0-point.x;
    float y = point.y-734.0+0.135*(x-253.5);
    float pitch = rest.x < 0.0 ? 16.0 : 20.0;
    float first = 253.5+0.5*(pitch-6.0);
    float center = first+clamp(round((x-first)/pitch)*pitch,0.0,80.0-pitch);
    float dx = max(0.0,abs(x-center+0.62*y)-0.5*(pitch-8.0));
    float d2 = dx*dx+y*y;
    colour += vec3(0.025,1.0,0.25)*(0.13*exp2(-0.034*d2)+0.034*exp2(-0.005*d2));
    if (id == panelLight) colour += vec3(0.10,0.22,0.12)*exp2(-0.14*d2);
  }
  if (wheel && point.x>57.0 && point.x<135.0 && abs(point.y)<80.0 &&
      (id == alloy || id == recess || id == titanium || id == shell)) {
    vec3 glow = vec3(0.0);
    for (int i=0; i<7; ++i) {
      float d2 = cx_slot_distance2(point,i);
      glow += cx_arc_lamp(rest.x>0.0,i)*(0.16*exp2(-0.036*d2)+0.074*exp2(-0.007*d2));
    }
    // Keep a dark divider between adjacent lenses.
    colour += glow*(id == recess ? 0.38 : 1.0)*2.1;
  }
  // The baked visibility already attenuates the base pigment. Apply it
  // to the reflected light too, especially under the lip and in the seals.
  if (!wheel && id != energy && id != panelLight && id != fairing)
    colour *= 1.0-0.85*uv.x;
  // The same light passes the far dash before it catches the nearer
  // yoke and grips. Use actual view depth so steering carries the glint.
  float power = float(pu.regs[0].r)*0.001;
  if (power > 0.0) {
    float pulse = float(pu.regs[0].g)*0.001;
    float path = clamp((0.72+position.z)*2.0,0.0,1.0);
    float delta = 1.42*(1.0-pulse)-path;
    float wave = exp2(-43.0*delta*delta)*smoothstep(0.0,0.18,pulse);
    vec3 tint = mix(vec3(0.035,0.59,1.0),vec3(0.10,1.0,0.76),smoothstep(0.1,0.68,path));
    if (id == dome) {
      float radius = clamp(uv.x*3.2,0.0,1.0);
      colour += power*(0.50+1.85*pulse)*vec3(0.82,1.45,1.85)*(1.0-radius*radius);
    } else if (id == panelLight) {
      colour += power*(0.51+1.82*wave)*vec3(1.0,1.2,1.9);
    } else if (id == shell || id == alloy || id == titanium || id == carbon || id == grip || id == paddle ||
               id == fairing || id == deck || id == bodyPaint || id == inlay) {
      // Grazing light from the glass catches the bevels as they turn.
      float edge = pow(max(0.0,dot(n,normalize(vec3(-view.x,0.75,-0.38)))),2.0);
      float shine = 0.003+0.07*edge+0.055*rim+0.025*sky*sky;
      float wash = (0.25+0.8*metal+0.65*coat)*(0.65+0.86*pulse+6.6*wave);
      colour += tint*power*shine*wash;
    }
  }
  if (phase>=2 && (id == shell || id == titanium || id == alloy || id == carbon || id == grip))
    colour += (phase==3 ? vec3(1.0,0.36,0.035) : vec3(0.10,0.75,1.0))*(0.005+0.095*sky*sky)*(0.012+metal);
  colour = sqrt(max(colour,vec3(0.0)));
  colour = min(colour,vec3(0.78))+0.22*(1.0-exp(-max(colour-0.78,vec3(0.0))/0.22));
  return ivec4(round(clamp(colour,0.0,1.0)*255.0),255);
}

// The destruction pass uses premultiplied colour. Scattering smoke can obscure
// the background, while sparks and the light cast on the road only add light.
ivec4 cx_blast() {
  vec2 p = v_tc[0].xy;
  float kind = v_tc[0].z;
  float r2 = dot(p,p);
  vec4 c = v_c0;
  if (kind > 4.5) {
    // Sample the water film in metres, fixed to the road as the eye moves.
    vec2 uv = v_tc[5].xy * 0.42;
    vec3 surface = texture(tex[0], uv).rgb;
    float grain = clamp(0.9 + 1.4 * (surface.g - 0.5) + 1.1 * (surface.b - 0.5), 0.18, 1.8);
    float light = exp2(-9.0 * r2) * grain;
    c = vec4(c.rgb * c.a * light, 0.0);
  } else if (kind > 3.5) {
    // Footprint on the road plane. Ripple the leading edge with the same
    // relief map as the cloud so that the light breaks up as it travels.
    float grain = texture(tex[0], p * vec2(0.7, 2.8)).g - 0.5;
    float d = length(p) + 0.025 * grain;
    float crest = 1.0 - smoothstep(0.0, 0.067, abs(d - 0.73));
    float light = (0.13 * crest + exp2(-5.4 * r2)) * (1.0 + 0.55 * grain);
    c = vec4(c.rgb * c.a * light, 0.0);
  } else if (kind > 2.5) {
    float fade = smoothstep(-1.0, 0.76, p.x) * (1.0 - smoothstep(0.76, 1.0, p.x));
    float line = exp2(-36.0*p.y*p.y);
    vec3 filament = c.rgb * (0.38 * exp2(-5.5*p.y*p.y) + line) + vec3(0.4,0.42,0.19) * line;
    c = vec4(filament * c.a * fade, 0.0);
  } else if (kind > 1.5) {
    // Each plume carries its own orientation, birth time and seed. Advect
    // two noise scales over a curved front rather than sliding a tile across
    // the screen. R, G and B store height, fine noise and directional relief.
    float heat = v_tc[5].x;
    float seed = v_tc[5].y;
    float t = v_tc[5].z;
    vec2 uv = p * (0.23 + 0.085 * r2) + vec2(seed, seed * 1.719);
    vec3 a = texture(tex[0], uv + vec2(0.06,0.18)*t).rgb - 0.5;
    vec3 b = texture(tex[0], uv.yx * 1.97 + a.rg * 0.105 - vec2(0.16,0.04)*t).rgb - 0.5;
    float billow = a.r + 0.46*b.r + 0.17*b.g;
    float depth = 0.61 - r2 + 0.74*billow;
    float density = smoothstep(-0.15, 0.33, depth) * (1.0-smoothstep(0.68,1.0,r2));
    float lit = clamp(0.44 + 0.52*a.b + 0.21*b.b + 0.34*billow + 0.18*p.y, 0.0, 1.0);
    vec3 soot = mix(vec3(0.036,0.031,0.043), vec3(0.24,0.265,0.31), lit);
    float flame = heat + 0.42*depth + 0.54*billow + 0.15*a.b - 0.44;
    vec3 fire = mix(vec3(0.30,0.040,0.012), vec3(1.0,0.24,0.014), smoothstep(0.0,0.36,flame));
    fire = mix(fire, vec3(1.0,0.76,0.21), smoothstep(0.32,0.77,flame));
    fire = mix(fire, vec3(1.0,0.99,0.88), smoothstep(0.70,1.02,flame));
    float burn = smoothstep(-0.16,0.17,flame) * smoothstep(0.02,0.32,heat);
    float alpha = density * c.a;
    vec3 rgb = mix(soot + heat * vec3(0.19,0.04,0.008), fire, burn);
    c = vec4(rgb * alpha, alpha * (1.0-0.18*burn));
  } else if (kind > 0.5) {
    float halo = 0.48 * exp2(-7.0*r2) + exp2(-34.0*r2);
    c = vec4(c.rgb * c.a * halo, 0.0);
  } else {
    c.rgb *= c.a;
  }
  return ivec4(round(clamp(c,0.0,1.0) * 255.0));
}

// Shared by the posed pilot models and their smaller race portraits.
float pilot_line(float d, float halfWidth) {
  float aa = max(0.0001, 0.55 * fwidth(d));
  return 1.0 - smoothstep(halfWidth - aa, halfWidth + aa, abs(d));
}

// Recover local contrast in painted details (eyes, emblems and folds).
// Use the costume's sampler, including its wrap mode. Limit the correction
// at hard borders and fade out before a texel becomes smaller than a pixel.
float pilot_detail(vec2 uv, vec3 dye) {
  vec2 stepUV = 1.0 / vec2(textureSize(tex[1], 0));
  float weight = 1.0 - smoothstep(0.55, 1.65, length(fwidth(uv) / stepUV));
  vec2 x = vec2(stepUV.x, 0.0), y = vec2(0.0, stepUV.y);
  vec3 avg = (texture(tex[1], uv + x).rgb + texture(tex[1], uv - x).rgb +
              texture(tex[1], uv + y).rgb + texture(tex[1], uv - y).rgb) * 0.25;
  return weight * clamp(dot(dye - avg, vec3(0.27, 0.61, 0.12)), -0.10, 0.10);
}

vec3 pilot_key() {
  vec3 fill = normalize(vec3(-0.54, 0.82, 0.64));
  vec3 local = v_tc[6] * inversesqrt(max(dot(v_tc[6], v_tc[6]), 1e-12));
  float strength = clamp(dot(v_tc[7], vec3(0.27, 0.61, 0.12)), 0.0, 1.0);
  return normalize(fill + local * (0.62 * strength));
}

// The ordinary GX program already composited the decals, costume colour,
// facial animation and light channels. Only refine the lit RGB here.
// Finish indices follow SHCTVLAMPGEDRBK in cx_pilot.cpp.
ivec3 cx_costume(ivec3 rgb) {
  int finish = int(pu.efb.w) & 15;
  bool portrait = (int(pu.efb.w) & 16) != 0;
  bool small = pu.efb.w >= 32.0;
  vec3 profile = small ? vec3(0.0) : v_tc[5];
  vec3 c = vec3(rgb) / 255.0;
  vec3 p = v_charge.xyz;
  vec3 v = -p * inversesqrt(max(1e-12, dot(p, p)));
  vec3 n = v_tc[4] * inversesqrt(max(1e-12, dot(v_tc[4], v_tc[4])));
  if (dot(n, v) < 0.0) n = -n;
  vec2 uv = v_tc[0].xy / (v_tc[0].z == 0.0 ? 1.0 : v_tc[0].z);
  vec2 texel = uv * vec2(textureSize(tex[1], 0));
  vec3 dye = texture(tex[1], uv).rgb;
  const vec3 luma = vec3(0.27, 0.61, 0.12);
  float relief = dot(dye, luma);
  float value = dot(c, luma);
  if (!small) {
    float detail = pilot_detail(uv, dye);
    c *= 1.0 + detail * 1.9;
    relief += detail * 0.45;
  }
  float bright = max(c.r, max(c.g, c.b));
  vec3 tint = c / max(0.09, bright);

  // The pattern is fixed to the skin of the model. Fade each thread
  // separately before it can sparkle during hand and head movements.
  vec2 diagonal = vec2(texel.x + texel.y, texel.x - texel.y) * 0.19;
  vec2 thread = cos(6.283185 * diagonal) * (1.0 - smoothstep(vec2(0.16), vec2(0.49), fwidth(diagonal)));
  float weave = 0.5 * (thread.x + thread.y);
  float bump = 0.45;
  float gloss = 0.12;
  float power = 12.0;
  float coat = 0.0;
  float rimGain = 0.48;
  vec3 spec = vec3(0.96, 0.98, 1.0);
  vec3 glow = vec3(0.0);

  // These are individual limb panels, never whole-body or portrait atlases.
  // Both sides use the same inset even on mirrored parts of a costume.
  if (finish >= 12) {
    bool armor = finish == 13;
    bool leather = finish == 14;
    float x = abs(fract(uv.x) - 0.5);
    float d = x - 0.30 + (armor ? 0.11 : 0.076) * smoothstep(0.23, 0.74, uv.y);
    float visible = 1.0 - smoothstep(0.025, 0.105, fwidth(uv.x) + fwidth(uv.y));
    float seam = pilot_line(d, armor ? 0.015 : 0.010);
    float lip = pilot_line(d + 0.018, 0.006);
    float panel = smoothstep(0.0, 0.03, d);
    float stitch = uv.y * (leather ? 31.0 : 17.0) - (leather ? 0.0 : 2.8 * x);
    float aa = 1.0 - smoothstep(0.19, 0.50, fwidth(stitch));
    float rib = 0.5 + 0.5 * cos(6.283185 * stitch);
    if (leather) lip *= aa * smoothstep(0.25, 0.55, rib);
    if (armor) {
      float channel = pilot_line(uv.y - 0.74 - 0.18 * x, 0.012);
      seam = max(seam, channel);
      lip = max(lip, pilot_line(uv.y - 0.718 - 0.18 * x, 0.006));
    }
    float grooves = panel * aa * rib * (leather ? 0.0 : 0.22);
    c *= 1.0 - visible * (0.50 * seam + 0.22 * panel + grooves);
    c += visible * lip * mix(tint, vec3(0.86, 0.93, 1.0), 0.6) * (armor ? 0.39 : 0.24);
    relief += visible * (0.076 * lip - 0.11 * seam - 0.13 * grooves);
    finish = armor ? 7 : (leather ? 5 : 3);
  }

  if (finish == 0) { // skin
    c *= vec3(1.05, 1.00, 0.97);
    spec = vec3(1.0, 0.72, 0.56);
    gloss = 0.10;
    power = 26.0;
    bump = 0.25;
    rimGain = 0.29;
  } else if (finish == 1) { // hair and fur
    spec = mix(tint, vec3(1.0, 0.92, 0.82), 0.37);
    bump = 1.15;
    gloss = 0.17;
    float strand = texel.x * 0.26 + 0.15 * sin(texel.y * 0.45);
    float fibre = cos(6.283185 * strand) * (1.0 - smoothstep(0.18, 0.48, fwidth(strand)));
    c *= 1.01 + 0.12 * fibre;
    relief += 0.07 * fibre;
  } else if (finish == 2 || finish == 3 || finish == 4) {
    // Woven cloth, fitted racing suits and satin capes.
    bool suit = finish == 3;
    bool satin = finish == 4;
    spec = mix(tint, vec3(0.85, 0.93, 1.0), satin ? 0.38 : 0.57);
    c *= 1.035 + (satin ? 0.018 : 0.085) * weave;
    relief += (satin ? 0.012 : 0.068) * weave;
    bump = suit ? 0.80 : 0.51;
    gloss = suit ? 0.25 : (satin ? 0.33 : 0.078);
    power = suit ? 15.0 : (satin ? 24.0 : 6.0);
    rimGain = satin ? 0.51 : 0.53;
  } else if (finish == 5) { // hide, belts and gloves
    c *= 1.035 + 0.036 * weave;
    relief += 0.055 * weave;
    bump = 1.0;
    gloss = 0.20;
    power = 21.0;
    spec = mix(tint, vec3(1.0, 0.94, 0.85), 0.72);
  } else if (finish == 6) { // reptile scales and shell
    vec2 cell = texel / 8.0;
    float weight = 1.0 - smoothstep(0.14, 0.48, length(fwidth(cell)));
    cell.x += floor(cell.y) * 0.5;
    float scale = 1.0 - smoothstep(0.33, 0.52, length(fract(cell) - 0.5));
    relief += 0.16 * weight * scale;
    c *= 1.08 + 0.13 * weight * (scale - 0.5);
    bump = 1.17;
    gloss = 0.31;
    power = 25.0;
    coat = 0.18;
  } else if (finish == 7 || finish == 8) { // alloy and painted armor
    bool metal = finish == 7;
    spec = mix(tint, vec3(1.0), metal ? 0.27 : 0.83);
    bump = metal ? 1.06 : 0.55;
    c *= metal ? 0.78 : 0.96;
    gloss = metal ? 0.73 : 0.49;
    power = metal ? 37.0 : 53.0;
    coat = metal ? 0.76 : 0.48;
    rimGain = 0.82;
  } else if (finish == 9) { // smoked lenses
    c *= 0.75;
    spec = vec3(0.47, 0.76, 1.0);
    bump = 0.08;
    gloss = 0.58;
    power = 79.0;
    coat = 0.53;
  } else if (finish == 10) { // preserve iris and eyelid contrast
    bump = 0.03;
    gloss = 0.52;
    power = 91.0;
    rimGain = 0.08;
  } else if (finish == 11) { // recessed lamps
    glow = dye * smoothstep(0.22, 0.9, max(dye.r, max(dye.g, dye.b))) * 0.52;
    power = 38.0;
    coat = 0.23;
  }

  // The bevel is geometry. Shade its rolled edge and inset separately.
  // Finish IDs are GX_TRIM_* in gx.h. Welts take the current outfit dye.
  int trim = int(profile.x + 0.5);
  if (trim != 0) {
    float d = abs(profile.y);
    float crown = 1.0 - smoothstep(0.48, 0.95, d);
    bool welt = trim == 4;
    vec3 metal = trim == 2 ? vec3(0.91, 0.59, 0.19) : vec3(0.64, 0.72, 0.82);
    if (trim >= 3) metal *= 0.23;
    float threadMask = pilot_line(d - 0.46, 0.13);
    vec3 top = welt ? c * 1.16 + 0.07 * threadMask : metal;
    c = mix(c * 0.24, top, crown);
    relief = 0.35 * crown + 0.075 * threadMask;
    bump = 1.25;
    spec = welt ? spec : mix(metal, vec3(1.0), 0.62);
    gloss = welt ? 0.13 : 0.56;
    power = welt ? 12.0 : 35.0;
    coat = welt ? 0.0 : 0.62;
    if (trim >= 5) {
      vec3 lamp = trim == 5 ? vec3(0.10, 0.89, 1.0) : vec3(1.0, 0.10, 0.045);
      glow = lamp * pilot_line(profile.y, 0.36);
    }
  }

  // Convert the signed gradient of the local dye and fibre relief into
  // a tangent perturbation on the posed surface. This also handles mirrored UVs.
  vec3 dx = dFdx(p), dy = dFdy(p);
  vec3 sx = cross(dy, n), sy = cross(n, dx);
  vec3 grad = sx * dFdx(relief) + sy * dFdy(relief);
  float footprint = max(0.1, length(fwidth(texel)));
  grad *= sign(dot(dx, sx)) * min(3.0, 2.45 / footprint) * bump / max(length(dx) + length(dy), 1e-8);
  n = normalize(n - grad / max(1.0, 2.8 * length(grad)) + 1e-6 * v);
  vec3 r = reflect(-v, n);
  vec3 key = pilot_key();
  float facing = max(dot(n, v), 0.0);
  float edge = pow(max(1.0 - facing, 0.0), 2.4);
  float kick = max(dot(n, normalize(vec3(0.93, 0.45, -0.37))), 0.0);
  float highlight = pow(max(dot(r, key), 0.0), power);
  if (finish == 1 || finish == 4) {
    vec3 strand = dx * dFdy(uv.x) - dy * dFdx(uv.x);
    strand *= inversesqrt(max(dot(strand, strand), 1e-20));
    float lean = dot(strand, normalize(key + v));
    highlight += exp2(-28.0 * lean * lean) * max(n.y + 0.14, 0.0);
  }
  float strip = pilot_line(r.y - 0.30 + 0.19 * r.x, 0.065) * abs(r.x);
  float box = pilot_line(r.x + 0.29 * r.z + 0.31, 0.13) * max(r.y, 0.0);
  vec3 light = mix(vec3(0.60, 0.55, 0.64), vec3(0.98, 1.05, 1.15), 0.5 + 0.5 * n.y);
  float diffuse = dot(n, key);
  light += vec3(0.43, 0.37, 0.29) * max(diffuse, 0.0);
  if (finish == 0) {
    // Warmth around the terminator, without tinting the whites of the eyes.
    light += vec3(0.19, 0.10, 0.056) * (1.0 - smoothstep(0.0, 0.74, abs(diffuse)));
  }
  vec3 color = c * light;
  color += spec * (gloss * highlight + coat * (0.50 * strip + 0.68 * box + 0.19 * smoothstep(0.0, 0.54, r.y)));
  color += rimGain * vec3(0.38, 0.69, 1.0) * (kick * kick * kick + edge * (0.29 + n.x * 0.25));
  color += rimGain * vec3(1.0, 0.64, 0.31) * edge * max(-n.x, 0.0) * 0.59;
  color *= 1.0 - 0.31 * profile.z;
  if (finish >= 2 && finish <= 4) color += 0.21 * edge * spec;
  color += glow;
  vec3 over = max(vec3(0.0), color - 0.84);
  color += over / (1.0 + 6.25 * over) - over;
  // Respect black silhouettes, scene fades and the smaller portrait target.
  color = mix(vec3(rgb) / 255.0, color, smoothstep(0.0, 0.11, value) * (portrait || small ? 0.66 : 1.0));
  return ivec3(round(clamp(color, 0.0, 1.0) * 255.0));
}

ivec4 cx_pilot() {
  int slot = pu.regs[0].x;
  vec2 uv = v_tc[0].xy;
  vec3 c = texture(tex[1], uv).rgb;
  c *= 1.0 + 1.85 * pilot_detail(uv, c);
  vec3 v = normalize(v_tc[4]);
  vec3 n = v_tc[1] * inversesqrt(max(1e-12, dot(v_tc[1], v_tc[1])));
  if (dot(n, v) < 0.0) n = -n;
  vec3 face = cross(dFdx(v_tc[4]), dFdy(v_tc[4]));
  face *= inversesqrt(max(dot(face, face), 1e-24));
  if (dot(face, n) < 0.0) face = -face;

  bool suit = slot == 0 || slot == 5 || slot == 6 || slot == 26;
  bool helmet = slot == 20 || slot == 21;
  bool gold = slot == 1 || slot == 7 || slot == 23 || slot == 25 || slot == 29;
  float hard = 0.0;
  float sheen = 0.06;
  float relief = 0.0;
  float accent = 0.0;
  vec3 specColor = vec3(1.0);
  // Fade fine detail before the weave goes subpixel, including at the silhouette.
  vec2 thread = vec2(uv.x + uv.y, uv.x - uv.y) * 32.0;
  vec2 attenuation = 1.0 - smoothstep(vec2(0.16), vec2(0.5), fwidth(thread));
  float weave = dot(cos(6.283185 * thread), attenuation) * 0.5;
  float y = dot(c, vec3(0.27, 0.60, 0.13));
  if (suit) {
    // Stretch panels with inset seams following the atlas of each limb.
    float d = 2.0;
    if (slot == 5) {
      float chest = abs(fract(uv.x * 2.0) - 0.5);
      d = chest - 0.34 + 0.135 * smoothstep(0.39, 0.72, uv.y);
    } else if (slot == 26) {
      d = uv.x - 0.43 + 0.06 * smoothstep(0.48, 0.70, uv.y);
    } else if (slot == 0) {
      d = uv.y - 0.51 + 0.055 * cos(uv.x * 6.283185);
    }
    float fade = slot == 26 ? smoothstep(0.38, 0.49, uv.y) : 1.0;
    float panel = smoothstep(0.0, 0.025, d) * fade;
    float ribs = pilot_line(fract(uv.y * 24.0 - 4.0 * uv.x) - 0.5, 0.17) * panel;
    ribs *= 1.0 - smoothstep(0.02, 0.16, d);
    float seam = pilot_line(d, 0.012) * fade;
    float cord = pilot_line(d + 0.016, 0.005) * fade;
    float edge = slot == 0 ? 0.64 : 0.39;
    c = c * vec3(1.04, 1.31, 1.13) + 0.035 * vec3(0.48, 0.85, 1.0);
    c *= (1.0 - 0.30 * panel - 0.21 * ribs - 0.50 * seam + 0.053 * weave);
    c += vec3(0.28, 0.55, 0.88) * (cord * edge);
    sheen = 0.16 - 0.065 * panel;
    hard = 0.15;
    specColor = vec3(0.55, 0.77, 1.0);
    relief = y * 0.65 + 0.042 * cord - 0.063 * seam - 0.022 * ribs;
  } else if (gold || helmet) {
    float plate = helmet ? smoothstep(0.10, 0.29, c.g - 0.32 * c.r) : 1.0;
    vec3 metal = c * vec3(1.17, 1.05, 0.80) + vec3(0.04, 0.018, 0.008);
    if (slot == 29) metal *= 0.73;
    if (slot == 1) metal *= vec3(1.0, 1.14, 0.97);
    vec3 lacquer = c * vec3(1.28, 0.64, 0.72);
    c = mix(lacquer, metal, plate);
    specColor = mix(vec3(1.0, 0.85, 0.86), vec3(1.0, 0.83, 0.54), plate);
    hard = 0.90;
    sheen = mix(0.49, 0.66, plate);
    relief = y * mix(0.2, 1.12, plate);
    if (slot == 23) {
      // Machined recess around the helmet earpiece.
      float radius = length(uv - 0.5);
      float ring = pilot_line(radius - 0.295, 0.040);
      c *= 1.0 - 0.62 * ring - 0.20 * smoothstep(0.30, 0.46, radius);
      relief -= 0.25 * ring;
    }
    if (slot == 1 || slot == 25) {
      // Chased channels between raised cuffs and greave rims.
      float x = abs(uv.x - 0.5);
      float d = slot == 1 ? x - 0.13 - 0.21 * (uv.y - 0.35) : x - 0.105;
      float within = slot == 1 ? step(0.18, uv.y) * step(uv.y, 0.68) : step(0.57, uv.y) * step(uv.y, 0.90);
      float groove = pilot_line(d, 0.010) * within;
      float recess = smoothstep(0.0, 0.02, d) * within;
      float etch = pilot_line(d + 0.018, 0.005) * within;
      c *= 1.0 - 0.71 * groove - 0.35 * recess;
      c += etch * vec3(0.31, 0.18, 0.08);
      if (slot == 1) {
        float rib = pilot_line(fract(uv.y * 19.0 - x * 3.0) - 0.5, 0.14);
        c *= 1.0 - 0.20 * rib * recess;
      }
      relief -= groove * 0.105;
      float piping = v_tc[0].z;
      if (piping > 0.5) {
        bool bevel = abs(piping - 2.0) > 0.4;
        if (bevel) n = normalize(mix(n, face, 0.78));
        c = bevel ? vec3(0.52, 0.26, 0.07) : vec3(0.97, 0.71, 0.30);
      }
    }
  } else if (slot == 2 || slot == 3 || slot == 15) {
    // Ceramic shell, dark lining, holster and steel buckle.
    float silver = smoothstep(0.32, 0.58, y);
    c *= slot == 15 ? vec3(0.92, 0.93, 1.04) : vec3(0.74, 0.80, 0.90);
    hard = 0.58 + 0.27 * silver;
    sheen = 0.11 + 0.29 * silver;
    if (slot == 2) {
      // Recessed rim and overlapping flight-feather inlays on the pauldron.
      float border = uv.y - 0.84 + 0.085 * abs(uv.x - 0.56);
      float inset = smoothstep(-0.02, 0.0, border);
      float trim = pilot_line(border, 0.014);
      c *= 1.0 - 0.69 * inset;
      c += vec3(0.85, 0.47, 0.09) * trim;
      vec2 p = vec2(uv.x - 0.55, uv.y - 0.54);
      float wings = 0.0;
      for (int i = 0; i < 3; ++i) {
        float a = float(i);
        float tip = abs(p.x + 0.027 * a) / (0.25 - 0.048 * a);
        float f = p.y - p.x * 0.35 + p.x * p.x * 0.43 + 0.087 - a * 0.08;
        wings += (1.0 - smoothstep(0.015, 0.035, abs(f) + 0.016 * tip)) * (1.0 - smoothstep(0.88, 1.0, tip));
      }
      accent = max(wings, trim);
      c = mix(c, vec3(0.09, 0.19, 0.42), wings);
    } else if (slot == 15 && uv.x >= 0.75 && uv.y < 0.5) {
      // Two mirrored halves of the metal belt clasp.
      vec2 p = (uv - vec2(0.874, 0.374)) * 8.6;
      p.x = abs(p.x);
      float radius = length(p);
      float bezel = pilot_line(radius - 0.83, 0.10);
      float wing = pilot_line(p.y + 0.83 * p.x - 0.20, 0.145) * (1.0 - smoothstep(0.47, 0.63, p.x));
      c = mix(vec3(0.035, 0.055, 0.12), c, smoothstep(0.60, 0.74, radius));
      c += vec3(0.22, 0.24, 0.29) * bezel + vec3(0.96, 0.65, 0.16) * wing;
      accent = bezel + wing;
      sheen *= 0.27 + 0.73 * smoothstep(0.52, 0.8, radius);
    }
    relief = y * 0.50 + accent * 0.13;
  } else if (slot >= 17 && slot <= 19) {
    c *= vec3(0.99, 0.90, 0.66) * (1.0 + 0.05 * weave);
    specColor = vec3(1.0, 0.84, 0.52);
    sheen = slot == 17 ? 0.23 : 0.64;
    hard = slot == 17 ? 0.35 : 0.81;
    relief = y;
    if (slot == 19) {
      float channel = pilot_line(abs(uv.x - 0.5) + 0.24 * uv.y - 0.35, 0.035);
      c *= 1.0 - 0.46 * channel;
      relief -= 0.17 * channel;
    }
  } else if (slot == 28 || slot == 9 || slot == 8) {
    c *= vec3(1.10, 0.98, 0.72) * (1.0 + 0.055 * weave);
    relief = y * 0.6;
  } else if (slot == 24 || slot == 27) {
    c *= vec3(1.09, 1.02, 0.98);
    specColor = vec3(1.0, 0.72, 0.48);
    relief = y * 0.48;
  }

  // Screen-space surface gradient of the animated atlas. Scale derivatives
  // with the projected texel footprint, so highlights stay on the embossing.
  vec3 dx = -dFdx(v_tc[4]), dy = -dFdy(v_tc[4]);
  vec3 sx = cross(dy, n), sy = cross(n, dx);
  float det = dot(dx, sx);
  vec3 grad = sx * dFdx(relief) + sy * dFdy(relief);
  float footprint = max(0.001, length(fwidth(uv)));
  float strength = min(2.2, 0.043 / footprint);
  vec3 bump = grad * (strength * sign(det) / max(length(dx) + length(dy), 1e-8));
  if (dot(n, n) < 0.5) n = v;
  n = normalize(n - bump / max(1.0, length(bump) * 2.2));

  // Broad key, cool rear strip and a warm bounce below the helmet.
  float facing = max(dot(n, v), 0.0);
  float rim = pow(max(1.0 - facing, 0.0), 2.6);
  vec3 r = reflect(-v, n);
  vec3 key = pilot_key();
  float light = max(dot(n, key), 0.0);
  float kick = max(dot(n, normalize(vec3(0.93, 0.45, -0.37))), 0.0);
  vec3 fill = mix(vec3(0.36, 0.29, 0.34), vec3(0.62, 0.69, 0.89), 0.5 + 0.5 * n.y);
  vec3 col = c * (fill + light * vec3(0.65, 0.61, 0.56) + kick * vec3(0.25, 0.42, 0.72));
  float lobe = pow(max(dot(key, r), 0.0), mix(4.0, 56.0, hard * hard));
  float strips = pilot_line(r.y - 0.32 + r.x * 0.14, 0.077) * abs(r.x);
  float panel = pilot_line(r.x + 0.33 * r.z + 0.28, 0.16) * max(r.y, 0.0);
  col += sheen * specColor * (lobe + hard * (0.54 * strips + 0.68 * panel + 0.14 * smoothstep(0.02, 0.55, r.y)));
  col += vec3(0.29, 0.64, 1.0) * (0.49 * kick * kick * kick + rim * (0.23 + 0.26 * n.x));
  col += vec3(1.0, 0.61, 0.24) * (0.34 * rim * max(-n.x, 0.0));
  if (slot == 12) {
    // The lens uses the second texcoord set. Keep the separately posed eyes.
    col = mix(vec3(0.012, 0.019, 0.05), vec3(0.09, 0.23, 0.43), 1.0 - v_tc[5].x);
    float glint = pilot_line(r.x + 0.29 * r.y + 0.54, 0.049);
    col += vec3(0.48, 0.78, 1.0) * (0.34 * strips + 0.35 * rim + 0.29 * lobe + 0.45 * glint);
  }
  col *= 1.0 - 0.31 * v_tc[5].z;
  if (slot == 11) col = c * vec3(0.89, 1.0, 1.13);
  vec3 over = max(vec3(0.0), col - 0.84);
  col += over / (1.0 + 6.25 * over) - over;
  return ivec4(round(clamp(vec4(col, pu.efb.w), 0.0, 1.0) * 255.0));
}

ivec4 cx_material(uint flags) {
  if ((flags & 4096u) != 0u) {
    // Groovy Taxi. The letters scroll once per 256 game ticks behind stationary LEDs.
    vec2 uv = v_tc[0].xy + vec2(float(pu.regs[1].a) / 255.0, 0.0);
    vec3 text = texture(tex[0], uv).rgb;
    float mask = texture(tex[1], v_tc[5].xy).r;
    return ivec4(round(vec4(text, mask * pu.efb.w) * 255.0));
  }
  if ((flags & 1024u) != 0u) return cx_pilot();
  if ((flags & 512u) != 0u) return cx_blast();
  if ((flags & 128u) != 0u) {
    vec4 ink = v_c0;
    if (v_tc[0].z > 1.5) {
      // Additive plasma with a hot filament, a coloured sheath and a
      // bright leading tip. Feather the filament at native resolution.
      vec2 p = v_tc[0].xy;
      float tip = exp2(-140.0*(p.x-0.84)*(p.x-0.84));
      float w = 0.074+0.085*tip;
      float aa = max(w,0.48*fwidth(p.y));
      float core = exp2(-p.y*p.y/(aa*aa))*w/aa;
      float trail = smoothstep(0.0,0.78,p.x)*(1.0-smoothstep(0.84,1.0,p.x));
      float halo = 0.36*exp2(-19.0*p.y*p.y)+0.13*exp2(-5.5*p.y*p.y);
      ink.rgb = min(vec3(1.0),ink.rgb*halo*(1.0+tip)+vec3(0.88,1.0,1.0)*core);
      ink.a *= trail;
    } else if (v_tc[0].z > 0.5) {
      ink.a *= exp2(-5.6 * dot(v_tc[0].xy,v_tc[0].xy));
    }
    return ivec4(round(255.0 * ink));
  }
  if ((flags & 256u) != 0u) return cx_cockpit();
  if ((flags & 96u) != 0u) return cx_recharge_particle(flags >> 5);
  if ((flags & 16u) != 0u) return cx_exhaust();
  vec2 uv = v_tc[0].xy;
  float coat = v_tc[0].z;
  vec4 pigment = v_c0;
  if ((flags & 2u) != 0u) pigment *= texture(tex[0], uv);
  vec3 base = mix(pow((pigment.rgb + 0.055) / 1.055, vec3(2.4)), pigment.rgb / 12.92,
                  lessThanEqual(pigment.rgb, vec3(0.04045)));
  if (v_c1.a > 0.5) {
    if (pu.konst[3].a != 0)
      base *= pow(vec3(pu.konst[3].rgb) / 255.0, vec3(2.2));
    else
      base = cx_livery(base, pu.regs[1].a);
  }

  vec3 n = normalize(v_tc[1]);
  if ((flags & 4u) != 0u) {
    vec3 bump = texture(tex[1], uv).xyz * 2.0 - 1.0;
    bump.xy *= v_tc[5].z;
    n = normalize(mat3(normalize(v_tc[2]), normalize(v_tc[3]), n) * bump);
  }
  vec3 orm = (flags & 8u) != 0u ? texture(tex[2], uv).rgb : vec3(1.0);
  float metal = v_tc[5].x * orm.b;
  float rough = clamp(v_tc[5].y * orm.g, 0.08, 1.0);
  vec3 v = normalize(v_tc[4]);
  if (dot(n, v) < 0.0) n = -n;  // the hull and cockpit have double-sided materials
  vec3 r = reflect(-v, n);

  // The race light, ambient register and atmospheric colour belong to the
  // current view. Use them for a broad, low-frequency environment on the paint.
  vec3 l = v_tc[6] * inversesqrt(max(dot(v_tc[6],v_tc[6]), 1e-6));
  vec3 key = v_tc[7];
  vec3 ambient = vec3(pu.konst[2].rgb) / 255.0;
  vec3 haze = pu.fog_color.rgb / 255.0;
  vec3 zenith = vec3(.43,.48,.61) + .21 * ambient + .12 * key + .11 * haze;
  vec3 ground = vec3(.104,.114,.153) + .10 * ambient;
  vec3 fill = mix(ground, zenith, n.y * .5 + .5);
  vec3 diffuse = base * (1.0 - .63 * metal) * (fill + key * max(dot(n,l),0.0));

  // Broaden the horizon and the reflection of the directional source with
  // roughness. The outer varnish has its own narrower, energy-limited lobe.
  float blur = rough * rough;
  float gloss = 1.0 - rough;
  vec3 sky = mix(.13 * ground, .37 * zenith, smoothstep(-.2-blur,.42+blur,r.y));
  float horizon = 1.0 - smoothstep(.01,.12+blur,abs(r.y));
  sky += (.13 + .35*haze) * horizon * gloss;
  float angle = max(0.0,1.0-dot(r,l));
  float spec = 1.0 / (1.0 + angle / (.009 + blur * blur));
  float edge = pow(max(1.0-dot(n,v),0.0),5.0);
  vec3 fresnel = mix(mix(vec3(.035), base, metal), vec3(1.0), edge * gloss);
  vec3 reflection = fresnel * (sky + gloss * gloss * 5.2 * key * spec * spec);
  reflection += coat * (.04 + .96*edge) * (sky + key * (5.8 / (1.0 + 420.0 * angle)));
  // A glass edge reflects more of the environment and transmits less of the cabin.
  if (pigment.a < .99 && coat > .95) pigment.a = mix(pigment.a,.96,edge);

  // Compress the highlights and emissive lamps into the gamma-encoded EFB, then apply game colour effects.
  vec3 linear = (diffuse + reflection) * orm.r + 4.0 * v_c1.rgb;
  vec3 srgb = pow(1.0 - exp2(-1.75 * linear), vec3(0.50));
  vec3 rgb = srgb * vec3(pu.regs[2].rgb) + vec3(pu.regs[1].rgb);
  return ivec4(round(clamp(vec4(rgb, pigment.a * pu.efb.w * 255.0), 0.0, 255.0)));
}
