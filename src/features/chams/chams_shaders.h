#pragma once

namespace Features {

inline constexpr char kChamsShaderSource[] = R"(
cbuffer CBViewProjection : register(b0) {
  row_major float4x4 g_ViewProjection;
  float2 g_ScreenSize;
  float g_GlowWorldRadius;
  float g_OutlineWidth;
  float4 g_OutlineColor;
  int g_MapOcclusion;
  float g_MapBias;
  float2 g_MapPadding;
};

cbuffer CBBones : register(b1) {
  row_major float4x4 g_BoneMatrices[128];
};

cbuffer CBMaterial : register(b2) {
  float4 g_FillColor;
  float4 g_OccludedColor;
  float4 g_WireColor;
  float4 g_GradientColor;
  float3 g_Camera;
  float g_Alpha;
  float g_MinHeight;
  float g_InvHeight;
  float g_Time;
  float g_DeathProgress;
  int g_Material;
  int g_Palette;
  int g_Glow;
  int g_DeathEffect;
  float g_GlowStrength;
  float g_WorldScale;
  float g_Hidden;
  float g_MaterialStrength;
  float g_PaletteStrength;
  float g_GlowRim;
  int g_GradientDirection;
  int g_ReverseGradient;
};

cbuffer CBGlowSpread : register(b3) {
  int g_GlowStep;
  float3 _glowPad;
};

Texture2D<float4> g_EffectSource : register(t0);
Texture2D<float2> g_GlowSeeds : register(t1);
Texture2D<float> g_GlowRadius : register(t2);
Texture2D<float> g_MapDepth : register(t3);
SamplerState g_LinearSampler : register(s0);

struct MeshInput {
  float3 Position : POSITION;
  float3 Normal : NORMAL;
  uint4 BoneIndices : BLENDINDICES;
  float4 BoneWeights : BLENDWEIGHT;
};

struct MeshOutput {
  float4 Position : SV_POSITION;
  float3 WorldPos : TEXCOORD0;
  float3 Normal : TEXCOORD1;
  float3 RestPos : TEXCOORD2;
  float ClipW : TEXCOORD3;
};

float4 Project(float3 world) {
  float4 clipPosition = mul(g_ViewProjection, float4(world, 1));
  // The game and preview both use reversed depth based on clip W.
  clipPosition.z = 0.01;
  return clipPosition;
}

MeshOutput VS_Skinning(MeshInput input) {
  MeshOutput output = (MeshOutput)0;
  [unroll]
  for (int i = 0; i < 4; ++i) {
    float weight = input.BoneWeights[i];
    if (weight > 0.0001) {
      uint idx = input.BoneIndices[i];
      output.WorldPos += mul(g_BoneMatrices[idx], float4(input.Position, 1)).xyz * weight;
      output.Normal += mul((float3x3)g_BoneMatrices[idx], input.Normal) * weight;
    }
  }
  output.Position = Project(output.WorldPos);
  output.RestPos = input.Position;
  output.ClipW = output.Position.w;
  return output;
}

struct MapOutput {
  float4 Position : SV_POSITION;
  float ClipW : TEXCOORD0;
};

MapOutput VS_Map(float3 position : POSITION) {
  MapOutput output;
  output.Position = Project(position);
  output.ClipW = output.Position.w;
  return output;
}

float4 PS_MapDepth(MapOutput input) : SV_TARGET {
  // MIN blending keeps the nearest surface's view depth for every pixel.
  return float4(input.ClipW, 0, 0, 0);
}

float3 Rainbow(float hue) {
  float3 rgb = saturate(abs(frac(hue + float3(0, 0.666667, 0.333333)) * 6 - 3) - 1);
  return lerp(float3(0.13, 0.08, 0.20), rgb, 0.94);
}

float3 Gradient(float height, float3 low, float3 mid, float3 high) {
  return lerp(lerp(low, mid, smoothstep(0, 0.55, height)), high,
              smoothstep(0.48, 1, height));
}

float4 Palette(float3 rest, float4 baseColor, float hidden) {
  float height = saturate((rest.z - g_MinHeight) * g_InvHeight);
  float diagonal = rest.x * g_InvHeight;
  float lateral = rest.y * g_InvHeight * 1.65;
  if (g_GradientDirection == 1) height = saturate(0.5 + lateral);
  if (g_GradientDirection == 2) height = saturate(height + lateral * 0.62);
  if (g_GradientDirection == 3) height = saturate(length(float2(lateral, (height - 0.53) * 2.1)));
  if (g_ReverseGradient != 0) height = 1 - height;
  float4 color = baseColor;
  if (g_Palette == 1) {
    color = lerp(color, g_GradientColor, smoothstep(0.02, 0.98, height));
  } else if (g_Palette == 2) {
    color.rgb = Gradient(height, float3(0.29, 0.10, 0.96),
                         float3(1, 0.20, 0.59), float3(1, 0.76, 0.29));
  } else if (g_Palette == 3) {
    height = saturate(height + 0.10 * sin(g_Time * 1.65 + diagonal * 11));
    color.rgb = Gradient(height, float3(0.24, 0.12, 0.86),
                         float3(0.08, 0.77, 1), float3(0.30, 1, 0.62));
  } else if (g_Palette == 4) {
    color.rgb = Gradient(height, float3(0.07, 0.14, 0.45),
                         float3(0.08, 0.47, 0.98), float3(0.48, 1, 0.94));
  } else if (g_Palette == 5) {
    color.rgb = Gradient(height, float3(0.42, 0.05, 0.14),
                         float3(0.99, 0.20, 0.12), float3(1, 0.82, 0.25));
  } else if (g_Palette >= 6) {
    float hue = g_Time * 0.18;
    if (g_Palette == 7) hue += height * 0.88;
    if (g_Palette == 8) {
      hue += height * 1.25 + diagonal * 1.34 +
             0.12 * sin(rest.y * g_InvHeight * 12 + g_Time * 2);
    }
    color.rgb = Rainbow(hue);
  }
  if (g_Palette >= 2 && hidden > 0) {
    color.rgb = lerp(color.rgb, baseColor.rgb, 0.32) * 0.82;
  }
  return lerp(baseColor, color, g_PaletteStrength);
}

float Hash(float3 value) {
  value = frac(value * 0.1031);
  value += dot(value, value.yzx + 33.33);
  return frac((value.x + value.y) * value.z);
}

float Dissolve(float3 rest) {
  if (g_DeathProgress <= 0) return 1;
  float3 cell = floor(rest * g_InvHeight * 85 + 73);
  float height = saturate((rest.z - g_MinHeight) * g_InvHeight);
  float arrival = Hash(cell) * 0.73 + height * 0.27;
  float distanceToEdge = arrival - g_DeathProgress * 2.65;
  clip(distanceToEdge);
  return smoothstep(0, 0.115, distanceToEdge);
}

void PS_Depth(MeshOutput input) {
  Dissolve(input.RestPos);
}

float PS_Silhouette() : SV_TARGET {
  return 1;
}

float PS_DyingSilhouette(MeshOutput input) : SV_TARGET {
  return smoothstep(0, 0.82, Dissolve(input.RestPos));
}
)" R"(
float3 WaterFlow(MeshOutput input, float3 pigment, float3 normalDir,
                 float3 viewDir, float3 lightDir) {
  // Rest coordinates keep the water attached to the skin during animation.
  float3 rest = input.RestPos * g_InvHeight;
  float3 flow = rest + float3(-0.027, 0.055, 0.20) * g_Time;
  float warp = sin(dot(flow, float3(9, -15, 8)));
  float a = sin(dot(flow, float3(18, 30, 34)) + warp * 1.6);
  float b = sin(dot(flow, float3(-27, 21, 28)) +
                1.15 * sin(dot(flow, float3(13, 11, -9))));
  float c = sin(dot(flow, float3(25, -19, 39)) - 1.4 * warp);
  float surface = 0.55 * a + 0.30 * b + 0.15 * c;

  // A surface gradient perturbs the reflections without needing mesh UVs.
  // Convert the ripple amplitude to the current world scale for the preview.
  float3 dx = ddx(input.WorldPos);
  float3 dy = ddy(input.WorldPos);
  float3 transverseX = cross(dy, normalDir);
  float3 transverseY = cross(normalDir, dx);
  float determinant = dot(dx, transverseX);
  float restFootprint = length(ddx(rest)) + length(ddy(rest));
  float3 gradientNumerator = transverseX * ddx(surface) + transverseY * ddy(surface);
  float3 wetNormal = normalDir;
  if (abs(determinant) > 1e-8) {
    float scale = (length(dx) + length(dy)) / max(0.00001, restFootprint);
    float3 gradient = gradientNumerator * (0.005 * scale / determinant);
    wetNormal = normalize(normalDir - gradient / max(1.0, length(gradient)));
  }

  float cell = abs(a + 0.62 * b + 0.32 * c);
  float detail = fwidth(cell);
  float caustics = (1 - smoothstep(0.03, 0.19 + detail * 0.45, cell)) *
                   (1 - smoothstep(0.30, 1.0, detail));
  caustics *= 0.62 + 0.38 * c;
  float diffuse = saturate(dot(wetNormal, lightDir));
  float gloss = pow(saturate(dot(reflect(-viewDir, wetNormal), lightDir)), 28);
  float grazing = pow(1 - saturate(dot(wetNormal, viewDir)), 3.5);
  float3 reflectionTint = lerp(pigment, 1, 0.42);
  return pigment * (0.27 + 0.50 * diffuse + 0.13 * surface) +
         reflectionTint * (caustics * 0.55 + gloss * 0.65 + grazing * 0.24);
}

float4 PS_Fill(MeshOutput input) : SV_TARGET {
  float edge = Dissolve(input.RestPos);
  float hidden = g_Hidden > 0.5 ? 1.0 : 0.0;
  if (g_MapOcclusion != 0) {
    float occluder = g_MapDepth.Load(int3(int2(input.Position.xy), 0));
    hidden = input.ClipW > occluder + g_MapBias ? 1.0 : 0.0;
  }
  float4 color = Palette(input.RestPos, lerp(g_FillColor, g_OccludedColor, hidden), hidden);
  float3 normalDir = normalize(input.Normal);
  float3 view = normalize(g_Camera - input.WorldPos);
  float3 light = normalize(float3(0.27, -0.75, 0.60));
  float lambert = saturate(dot(normalDir, light));
  float fresnel = 1 - saturate(dot(normalDir, view));
  float3 rgb = color.rgb;
  float alpha = color.a * g_Alpha;
  if (g_Material == 1) {
    rgb *= 0.35 + 0.65 * saturate(dot(normalDir, normalize(float3(0.3, 1, 0.5))));
  } else if (g_Material == 2) {
    float rim = pow(fresnel, 2.5);
    rgb = lerp(rgb, 1, rim * 0.7);
    alpha += rim * (1 - alpha) * 0.5;
  } else if (g_Material == 3) {
    float3 reflected = reflect(-view, normalDir);
    float sky = smoothstep(-0.09, 0.19, reflected.z);
    float strip = pow(saturate(1 - abs(reflected.y + 0.31)), 18);
    rgb = rgb * (0.20 + 0.68 * sky) + float3(0.55, 0.72, 0.95) * strip * 0.56;
    rgb += pow(fresnel, 3) * rgb * 0.62;
  } else if (g_Material == 4) {
    float3 face = normalize(cross(ddx(input.WorldPos), ddy(input.WorldPos)));
    float facets = abs(dot(face, light));
    float spectral = abs(dot(face, view));
    float3 prism = Rainbow(spectral * 0.83 + normalDir.y * 0.13);
    rgb = (rgb * (0.43 + 0.62 * facets) + prism * 0.32 * facets);
    rgb += pow(1 - spectral, 4) * float3(0.45, 0.67, 0.84);
  } else if (g_Material == 5) {
    float lines = smoothstep(0.12, 0.85, sin(input.RestPos.z * g_InvHeight * 157 - g_Time * 8));
    float sweep = pow(0.5 + 0.5 * sin(input.RestPos.z * g_InvHeight * 10 - g_Time * 3.2), 9);
    rgb = rgb * (0.50 + 0.45 * lines) + (0.28 + 0.42 * rgb) * (pow(fresnel, 2) + sweep * 0.5);
    alpha *= 0.31 + 0.26 * lines + 0.43 * max(fresnel, sweep);
  } else if (g_Material == 6) {
    float3 p = input.RestPos * g_InvHeight;
    float current = sin(p.z * 36 + sin(p.x * 17 - g_Time * 2.2) * 2.1 + g_Time * 4);
    float filaments = pow(0.5 + 0.5 * current, 6);
    rgb = rgb * (0.41 + 0.40 * lambert) +
          (0.26 + 0.50 * rgb) * filaments + rgb * pow(fresnel, 2) * 0.70;
  } else if (g_Material == 7) {
    rgb = WaterFlow(input, rgb, normalDir, view, light);
  }
  rgb = lerp(color.rgb, rgb, g_MaterialStrength);
  alpha = lerp(color.a * g_Alpha, alpha, g_MaterialStrength);
  if (g_Glow == 2 || g_Glow == 3) {
    float neon = g_Glow == 2 ? 0.92 : 0.37 * (1 + sin(g_Time * 3.6));
    float rim = saturate(pow(fresnel, g_Glow == 2 ? 5 : 2) * neon * g_GlowStrength * g_GlowRim);
    rgb += color.rgb * rim * 0.48;
  }
  rgb = lerp(lerp(color.rgb, 1, 0.65), rgb, edge);
  return float4(saturate(rgb), alpha);
}

float4 PS_Wire(MeshOutput input) : SV_TARGET {
  Dissolve(input.RestPos);
  return float4(g_WireColor.rgb, g_WireColor.a * g_Alpha);
}

struct GlowMask {
  float4 Color : SV_TARGET0;
  float Radius : SV_TARGET1;
  float2 Seed : SV_TARGET2;
};

GlowMask PS_GlowMask(MeshOutput input) {
  Dissolve(input.RestPos);
  float4 color = Palette(input.RestPos, g_FillColor, g_Hidden);
  float strength = g_Glow == 1 ? 0.51 : 0.93;
  if (g_Glow == 3) strength *= 0.67 + 0.33 * sin(g_Time * 3.6);
  float alpha = saturate(color.a * g_Alpha * g_GlowStrength * strength);
  clip(alpha * max(color.r, max(color.g, color.b)) - 0.001);
  float focalLength = 0.5 * g_ScreenSize.y * length(g_ViewProjection[1].xyz);
  float viewDepth = dot(g_ViewProjection[3], float4(input.WorldPos, 1));
  GlowMask mask;
  mask.Color = float4(color.rgb, alpha);
  mask.Radius = min(250.0, g_GlowWorldRadius * focalLength / max(viewDepth, 0.01));
  mask.Seed = input.Position.xy;
  return mask;
}

struct ScreenOutput {
  float4 Position : SV_POSITION;
  float2 UV : TEXCOORD0;
};

ScreenOutput VS_Screen(uint vertex : SV_VertexID) {
  ScreenOutput result;
  result.UV = float2((vertex << 1) & 2, vertex & 2);
  result.Position = float4(result.UV * float2(2, -2) + float2(-1, 1), 0, 1);
  return result;
}

float2 PS_SpreadGlow(ScreenOutput input) : SV_TARGET {
  int2 pixel = int2(input.Position.xy);
  float2 nearest = g_GlowSeeds.Load(int3(pixel, 0));
  float2 delta = nearest - input.Position.xy;
  float best = nearest.x > 0 ? dot(delta, delta) : 1e10;
  if (best == 0) return nearest;
  [unroll]
  for (int y = -1; y <= 1; ++y) {
    [unroll]
    for (int x = -1; x <= 1; ++x) {
      if (x == 0 && y == 0) continue;
      float2 seed = g_GlowSeeds.Load(int3(pixel + int2(x, y) * g_GlowStep, 0));
      float2 offset = seed - input.Position.xy;
      float distanceSquared = dot(offset, offset);
      if (seed.x > 0 && distanceSquared < best) {
        nearest = seed;
        best = distanceSquared;
      }
    }
  }
  return nearest;
}

float4 PS_Halo(ScreenOutput input) : SV_TARGET {
  uint width, height;
  g_GlowSeeds.GetDimensions(width, height);
  float2 dimensions = float2(width, height);
  float2 seed = g_GlowSeeds.Load(int3(int2(input.UV * dimensions), 0));
  if (seed.x == 0) return 0;
  int3 source = int3(int2(seed), 0);
  float radius = g_GlowRadius.Load(source);
  float distancePixels = length((input.UV - seed / dimensions) * g_ScreenSize);
  float strength = 1 - smoothstep(0, max(0.01, radius), distancePixels);
  float4 glow = g_EffectSource.Load(source);
  float inside = g_EffectSource.Sample(g_LinearSampler, input.UV).a;
  return float4(glow.rgb, glow.a * strength * (1 - inside));
}

float4 PS_Preview(ScreenOutput input) : SV_TARGET {
  float4 color = g_EffectSource.SampleLevel(g_LinearSampler, input.UV, 0);
  return color.a > 0.0001 ? float4(saturate(color.rgb / color.a), color.a) : 0;
}

float4 PS_Outline(ScreenOutput input) : SV_TARGET {
  float center = g_EffectSource.Sample(g_LinearSampler, input.UV).r;
  if (center >= 0.999) return 0;
  const float2 directions[16] = {
    float2(1, 0), float2(.924, .383), float2(.707, .707), float2(.383, .924),
    float2(0, 1), float2(-.383, .924), float2(-.707, .707), float2(-.924, .383),
    float2(-1, 0), float2(-.924, -.383), float2(-.707, -.707), float2(-.383, -.924),
    float2(0, -1), float2(.383, -.924), float2(.707, -.707), float2(.924, -.383)
  };
  float2 outer = g_OutlineWidth / g_ScreenSize;
  float coverage = 0;
  [unroll]
  for (int i = 0; i < 16; ++i) {
    coverage = max(coverage, g_EffectSource.Sample(g_LinearSampler, input.UV + directions[i] * outer).r);
  }
  if (g_OutlineWidth >= 3.0 && coverage < 0.999) {
    float2 inner = outer * 0.52;
    [unroll]
    for (int j = 0; j < 8; ++j) {
      coverage = max(coverage, g_EffectSource.Sample(g_LinearSampler, input.UV + directions[j * 2] * inner).r);
    }
  }
  return float4(g_OutlineColor.rgb, g_OutlineColor.a * saturate(coverage - center));
}

struct ParticleInput {
  float3 Origin : POSITION;
  float3 Rest : TEXCOORD0;
  float3 Velocity : TEXCOORD1;
  float Seed : TEXCOORD2;
  float2 SizeDelay : TEXCOORD3;
};

struct ParticleOutput {
  float4 Position : SV_POSITION;
  float2 UV : TEXCOORD0;
  float4 Color : COLOR0;
};

ParticleOutput VS_Particle(ParticleInput input, uint vertex : SV_VertexID) {
  ParticleOutput output;
  const float2 corners[4] = {float2(-1, -1), float2(-1, 1), float2(1, -1), float2(1, 1)};
  float2 corner = corners[vertex];
  float age = saturate((g_DeathProgress - input.SizeDelay.y) / (1 - input.SizeDelay.y));
  float travel = age * (1 - 0.36 * age);
  float3 world = input.Origin + input.Velocity * (g_WorldScale * travel);
  world.z += (g_DeathEffect == 3 ? 12 : -49) * age * age * g_WorldScale;
  output.Position = Project(world);

  float size = input.SizeDelay.x * g_WorldScale;
  size *= g_DeathEffect == 3 ? 0.7 + 1.7 * age : 1 - 0.48 * age;
  float pixels = clamp(size * g_ScreenSize.y / max(0.02, output.Position.w), 0.75, 28);
  float2 quad;
  if (g_DeathEffect == 2) {
    float3 velocity = input.Velocity * (1 - 0.72 * age);
    velocity.z -= 98 * age;
    float4 next = Project(world + velocity * (g_WorldScale * 0.04));
    float2 trail = (next.xy * output.Position.w - output.Position.xy * next.w) * g_ScreenSize;
    float2 along = normalize(trail + float2(0, 0.0001));
    quad = float2(along.y, -along.x) * (corner.x * 0.68) + along * (corner.y * 2.45);
  } else {
    float angle = (input.Seed * 2 - 1) * (6 + age * 10);
    float s, c;
    sincos(angle, s, c);
    quad = float2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
  }
  output.Position.xy += quad * (pixels * 2 / g_ScreenSize) * output.Position.w;
  output.UV = corner;

  float4 color = Palette(input.Rest, g_FillColor, g_Hidden);
  float energy = g_DeathEffect == 2 ? 0.64 : (g_DeathEffect == 1 ? 0.36 : 0.12);
  float fadeIn = smoothstep(input.SizeDelay.y, input.SizeDelay.y + 0.04, g_DeathProgress);
  float fadeOut = pow(1 - age, g_DeathEffect == 1 ? 1.9 : 1.35);
  output.Color = float4(lerp(color.rgb, 1, energy), fadeIn * fadeOut * color.a * g_Alpha);
  return output;
}

float4 PS_Particle(ParticleOutput input) : SV_TARGET {
  float2 uv = input.UV;
  float cloud = saturate(1 - dot(uv, uv));
  float shape = smoothstep(0, 0.18,
      min(0.68 - abs(uv.x * 1.2 + uv.y * 0.37), 0.86 - abs(uv.y - uv.x * 0.8)));
  float halo = cloud * cloud * 0.34;
  if (g_DeathEffect == 2) {
    shape = pow(saturate(1 - abs(uv.x) * 1.7), 3) * pow(saturate(1 - abs(uv.y)), 1.2);
  } else if (g_DeathEffect == 3) {
    shape = cloud * cloud * 0.26;
    halo = cloud * 0.10;
  }
  float3 color = lerp(input.Color.rgb, 1, shape * 0.48);
  return float4(color, input.Color.a * saturate(shape + halo));
}
)";

} // namespace Features
