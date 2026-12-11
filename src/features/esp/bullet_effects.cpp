#include "bullet_effects.h"
#include "core/world/vector_math.h"
#include "render/draw/draw_list.h"
#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <numbers>

namespace Features::BulletFx {
using namespace Core::World;
namespace {
using Color=std::array<float,4>;
constexpr float pi=std::numbers::pi_v<float>;
float Random(uint64_t seed,uint32_t index) {
  uint32_t v=static_cast<uint32_t>(seed)^static_cast<uint32_t>(seed>>32)^(index*0x9e3779b9u);
  v^=v>>16; v*=0x7feb352du; v^=v>>15; v*=0x846ca68bu; v^=v>>16;
  return static_cast<float>(v&0xffffffu)/16777215.0f;
}
Color ReadColor(const float *source,float alpha) {
  Color c{};
  for (size_t i=0;i<4;++i) c[i]=std::isfinite(source[i]) ? std::clamp(source[i],0.0f,1.0f) : 0;
  c[3]*=std::clamp(alpha,0.0f,1.0f); return c;
}
Color Mix(Color a,Color b,float t) {
  Color c{}; for(size_t i=0;i<4;++i) c[i]=a[i]+(b[i]-a[i])*t; return c;
}
void Basis(Vec normal,Vec &u,Vec &v) {
  u=Unit(Cross(std::abs(normal.z)>0.9f ? Vec{0,1,0} : Vec{0,0,1},normal));
  v=Unit(Cross(normal,u));
}
Vec At(Vec a,Vec b,float t) { return Add(a,Mul(Sub(b,a),t)); }
float Bounded(float value,float min,float max,float fallback) {
  return std::isfinite(value) ? std::clamp(value,min,max) : fallback;
}
bool ValidPosition(Vec p) {
  return Finite(p)&&std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})<=1e7f;
}
void Line(Geometry &g,Vec a,Vec b,Color color,float width,bool glow) {
  if (g.strokes.size()<768 && Finite(a)&&Finite(b)&&std::isfinite(width)&&width>0&&color[3]>0.001f)
    g.strokes.push_back({a,b,color,width,glow});
}
bool ScreenSegment(Vec a,Vec b,const SDK::Matrix4x4 &matrix,float width,float height,
                   SDK::Vector2 &start,SDK::Vector2 &end) {
  const auto clip=[&](Vec p,int row) { return matrix.m[row][0]*p.x+matrix.m[row][1]*p.y+matrix.m[row][2]*p.z+matrix.m[row][3]; };
  float wa=clip(a,3),wb=clip(b,3); constexpr float near=0.01f;
  if (!std::isfinite(wa)||!std::isfinite(wb)||(wa<near&&wb<near)) return false;
  if (wa<near) { a=At(a,b,(near-wa)/(wb-wa)); wa=near; }
  else if (wb<near) { b=At(b,a,(near-wb)/(wa-wb)); wb=near; }
  start={width*0.5f*(1+clip(a,0)/wa),height*0.5f*(1-clip(a,1)/wa)};
  end={width*0.5f*(1+clip(b,0)/wb),height*0.5f*(1-clip(b,1)/wb)};
  if (!std::isfinite(start.x)||!std::isfinite(start.y)||!std::isfinite(end.x)||!std::isfinite(end.y)) return false;
  float lo=0,hi=1; const float dx=end.x-start.x,dy=end.y-start.y;
  const auto bound=[&](float p,float q) {
    if (std::abs(p)<1e-8f) return q>=0;
    const float t=q/p; if(p<0)lo=std::max(lo,t);else hi=std::min(hi,t); return lo<=hi;
  };
  if (!bound(-dx,start.x)||!bound(dx,width-start.x)||!bound(-dy,start.y)||!bound(dy,height-start.y)) return false;
  end={start.x+hi*dx,start.y+hi*dy}; start={start.x+lo*dx,start.y+lo*dy}; return true;
}
template<class Emit> void Projected(std::span<const Stroke> strokes,const SDK::Matrix4x4 &matrix,
                                    int width,int height,Emit emit) {
  if (width<=0||height<=0) return;
  for(const auto &stroke:strokes) {
    SDK::Vector2 a{},b{};
    if(!ScreenSegment(stroke.a,stroke.b,matrix,static_cast<float>(width),static_cast<float>(height),a,b))continue;
    if(stroke.glow) {
      auto halo=stroke.color; halo[3]*=0.12f; emit(a,b,halo,stroke.width+7);
      halo=stroke.color; halo[3]*=0.24f; emit(a,b,halo,stroke.width+3);
    }
    emit(a,b,stroke.color,stroke.width);
  }
}
}

std::optional<SDK::Vector3> CalibratedMuzzleOrigin(const SDK::Matrix4x4 &matrix,Vec eye,float x,float y) {
  if(!ValidPosition(eye)||!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1)return std::nullopt;
  // Solve the actual view-projection rows: clip.x/clip.w and clip.y/clip.w
  // must equal the calibrated barrel position. This respects aspect/FOV/camera
  // rotation rather than adding a world-space right/down offset.
  const Vec a{matrix.m[0][0],matrix.m[0][1],matrix.m[0][2]};
  const Vec b{matrix.m[1][0],matrix.m[1][1],matrix.m[1][2]};
  const Vec c{matrix.m[3][0],matrix.m[3][1],matrix.m[3][2]};
  const float determinant=Dot(a,Cross(b,c));
  if(!std::isfinite(determinant)||std::abs(determinant)<1e-6f)return std::nullopt;
  constexpr float depth=20; // Synthetic visual depth only; does not change hit tracing.
  const float eyeW=Dot(c,eye)+matrix.m[3][3];
  const float w=eyeW+depth;
  const Vec rhs{(x*2-1)*w-matrix.m[0][3],(1-y*2)*w-matrix.m[1][3],w-matrix.m[3][3]};
  const auto point=Mul(Add(Add(Mul(Cross(b,c),rhs.x),Mul(Cross(c,a),rhs.y)),Mul(Cross(a,b),rhs.z)),1/determinant);
  if(!ValidPosition(point)||Length(Sub(point,eye))>256)return std::nullopt;
  return point;
}
void ResolveSurface(Tracer &tracer,const CollisionWorld &world) {
  tracer.geometryChecked=true; tracer.surfaceResolved=false;
  tracer.end=tracer.requestedEnd;
  if (!Finite(tracer.start)||!Finite(tracer.end)) return;
  const auto direction=Unit(Sub(tracer.end,tracer.start));
  if (Length(direction)<0.9f) return;
  SweepHit hit;
  if (tracer.observedImpact) {
    // A local probe preserves observed penetration endpoints, rather than snapping
    // them back to the first obstacle on the full shot ray.
    hit=world.Raycast(Sub(tracer.end,Mul(direction,12)),Add(tracer.end,Mul(direction,12)));
    if (!hit.hit||Length(Sub(hit.position,tracer.end))>12) return;
  } else {
    hit=world.Raycast(tracer.start,tracer.end);
    if (!hit.hit) return;
    tracer.end=hit.position;
  }
  tracer.hasImpact=true; tracer.surfaceResolved=true;
  tracer.impactPosition=hit.position; tracer.impactNormal=hit.normal;
}

Geometry Build(const Tracer &source,const EspConfig &s,float now,const CollisionWorld *world) {
  Tracer tracer=source;
  if(source.visualStartValid)tracer.start=source.visualStart;
  Geometry g; g.strokes.reserve(192);
  if (!ValidPosition(tracer.start)||!ValidPosition(tracer.end)||!std::isfinite(now)||!std::isfinite(tracer.createdAt)||
      !std::isfinite(tracer.expiresAt)||now<tracer.createdAt) return g;
  const float life=Bounded(s.bulletTracerLife,0.05f,10,0.85f);
  const float age=std::max(0.0f,now-tracer.createdAt);
  const float phase=std::fmod(age*Bounded(s.bulletTracerMotion,0.2f,3,1),4096.0f);
  const auto tick=static_cast<uint32_t>(phase*22);
  const float alpha=std::clamp((tracer.expiresAt-now)/life,0.0f,1.0f);
  const float width=Bounded(s.bulletTracerThickness,0.1f,10,2);
  const float glow=Bounded(s.bulletTracerGlow,0,2,0.8f);
  auto main=ReadColor(s.bulletTracerColor,alpha),accent=ReadColor(s.bulletTracerAccentColor,alpha);
  Color white{1,1,1,main[3]*0.9f};
  const auto direction=Unit(Sub(tracer.end,tracer.start));
  const float distance=Length(Sub(tracer.end,tracer.start));
  Vec u{},v{}; Basis(direction,u,v);
  const int style=std::clamp(s.bulletTracerStyle,0,4);
  const auto beam=[&](Vec a,Vec b,Color color,float thickness=1.0f) {
    if (glow>0) { auto halo=color;halo[3]*=glow*0.20f;Line(g,a,b,halo,width*thickness+4,true); }
    Line(g,a,b,color,width*thickness,false);
  };
  if(alpha>0&&distance>0.01f) {
    if(style==0) beam(tracer.start,tracer.end,main);
    if(style==1) {
      beam(tracer.start,tracer.end,ReadColor(s.bulletTracerColor,alpha*0.16f),0.6f);
      const int count=std::clamp(static_cast<int>(distance/28),12,40);
      const float amplitude=std::min(10.0f,distance*0.035f);
      Vec previous=tracer.start;
      for(int i=1;i<=count;++i) {
        const float t=static_cast<float>(i)/count,weight=std::sin(pi*t);
        const uint32_t sample=static_cast<uint32_t>(i)*7+tick*293;
        auto point=At(tracer.start,tracer.end,t);
        point=Add(point,Add(Mul(u,(Random(tracer.shotId,sample)*2-1)*amplitude*weight),
                            Mul(v,(Random(tracer.shotId,sample+1)*2-1)*amplitude*weight)));
        if(i==count)point=tracer.end;
        beam(previous,point,Mix(main,accent,Random(tracer.shotId,sample+2)),0.85f);
        Line(g,previous,point,white,std::max(0.7f,width*0.30f),false);
        if(i%5==0&&i<count-1) {
          auto tip=Add(point,Add(Mul(direction,distance*0.025f),Mul(u,(Random(tracer.shotId,sample+3)*2-1)*amplitude*2)));
          beam(point,tip,ReadColor(s.bulletTracerAccentColor,alpha*0.55f),0.5f);
        }
        previous=point;
      }
    }
    if(style==2) {
      beam(tracer.start,tracer.end,ReadColor(s.bulletTracerColor,alpha*0.35f),0.45f);
      constexpr int count=48;
      for(int strand=0;strand<2;++strand) {
        Vec previous=tracer.start;
        for(int i=1;i<=count;++i) {
          const float t=static_cast<float>(i)/count,angle=t*6*pi-phase*8+strand*pi;
          const float radius=std::min(7.0f,distance*0.025f)*std::sin(pi*t);
          auto point=Add(At(tracer.start,tracer.end,t),Add(Mul(u,std::cos(angle)*radius),Mul(v,std::sin(angle)*radius)));
          if(i==count)point=tracer.end;
          beam(previous,point,strand ? accent : main,0.65f); previous=point;
        }
      }
    }
    if(style==3) {
      beam(tracer.start,tracer.end,ReadColor(s.bulletTracerColor,alpha*0.20f),0.5f);
      constexpr int count=10;
      const float travel=std::fmod(phase*0.8f,1.0f);
      for(int i=0;i<count;++i) {
        const float a=std::fmod(static_cast<float>(i)/count+travel,1.0f),b=std::min(1.0f,a+0.045f);
        beam(At(tracer.start,tracer.end,a),At(tracer.start,tracer.end,b),Mix(main,accent,static_cast<float>(i)/count),1.4f);
      }
    }
    if(style==4) {
      beam(tracer.start,tracer.end,main,0.75f);
      for(uint32_t i=0;i<22;++i) {
        const float t=Random(tracer.shotId,i*5),speed=8+Random(tracer.shotId,i*5+1)*24;
        const float drift=std::min(age,1.5f)*speed*std::sin(pi*t);
        auto point=Add(At(tracer.start,tracer.end,t),Add(Mul(u,(Random(tracer.shotId,i*5+2)*2-1)*drift),Mul(v,drift*0.4f)));
        const auto tip=Sub(point,Mul(direction,2+Random(tracer.shotId,i*5+3)*7));
        Color ember=Mix(accent,Color{1,0.42f,0.09f,accent[3]},0.75f);
        beam(tip,point,ember,0.65f);
      }
    }
  }

  if (!tracer.hasImpact||!std::isfinite(tracer.impactFadeUntil)||now>=tracer.impactFadeUntil||
      !std::isfinite(tracer.impactStartedAt)||now<tracer.impactStartedAt) return g;
  int impact=std::clamp(s.bulletImpactStyle,0,5);
  if(impact==5)return g;
  if(impact==0)impact=style==1 ? 2 : (style==2||style==3) ? 3 : style==4 ? 4 : 1;
  const float impactLife=std::max(0.05f,tracer.impactFadeUntil-tracer.impactStartedAt);
  const float progress=std::clamp((now-tracer.impactStartedAt)/impactLife,0.0f,1.0f);
  auto color=ReadColor(s.bulletTracerImpactColor,(1-progress)*(1-progress));
  const auto impactAccent=ReadColor(s.bulletTracerAccentColor,color[3]);
  const float radius=Bounded(s.bulletTracerImpactRadius,0.1f,128,24);
  const float thickness=Bounded(s.bulletTracerImpactThickness,0.1f,16,2);
  // Without a verified surface only the beam is rendered. No camera-facing wall
  // decal or invented plane is substituted for missing collision geometry.
  if(!tracer.surfaceResolved||!Finite(tracer.impactPosition)||!Finite(tracer.impactNormal))return g;
  const auto normal=Unit(tracer.impactNormal);
  if(Length(normal)<0.9f)return g;
  Basis(normal,u,v);
  const auto center=Add(tracer.impactPosition,Mul(normal,0.25f));
  const auto supported=[&](Vec p) {
    if(!world)return true;
    const auto hit=world->Raycast(Add(p,Mul(normal,2)),Sub(p,Mul(normal,2)));
    return hit.hit&&Dot(hit.normal,normal)>0.85f&&Length(Sub(hit.position,p))<1;
  };
  const auto surface=[&](Vec a,Vec b,Color c,float w) {
    if(!supported(a)||!supported(b)||!supported(At(a,b,0.5f)))return;
    Line(g,a,b,c,w,glow>0);
  };
  const auto radial=[&](float angle,float r) { return Add(center,Add(Mul(u,std::cos(angle)*r),Mul(v,std::sin(angle)*r))); };
  const auto ring=[&](float r,Color c,int count,bool jagged=false) {
    Vec first{},previous{};
    for(int i=0;i<=count;++i) {
      const float angle=static_cast<float>(i)/count*2*pi;
      const float scale=jagged ? 0.88f+Random(tracer.shotId,static_cast<uint32_t>(i%count)+tick*181)*0.24f : 1;
      auto point=i==count ? first : radial(angle,r*scale);
      if(i==0)first=point; else surface(previous,point,c,thickness);
      previous=point;
    }
  };
  const float expansion=1-(1-progress)*(1-progress);
  if(impact==1) {
    ring(radius*(0.15f+0.85f*expansion),color,48);
    ring(radius*(0.08f+0.35f*expansion),Mix(color,impactAccent,0.6f),32);
  }
  if(impact==2) {
    ring(radius*(0.12f+0.22f*expansion),color,20,true);
    for(uint32_t branch=0;branch<9;++branch) {
      const float angle=static_cast<float>(branch)/9*2*pi+Random(tracer.shotId,branch+97)*0.3f;
      Vec previous=center;
      for(uint32_t i=1;i<=6;++i) {
        const float r=radius*(0.3f+0.7f*expansion)*static_cast<float>(i)/6;
        const float jitter=(Random(tracer.shotId,branch*31+i+tick*193)-0.5f)*0.7f;
        auto point=radial(angle+jitter,r);
        surface(previous,point,Mix(color,impactAccent,static_cast<float>(i)/6),thickness*0.75f);
        if(i==4) surface(point,radial(angle+jitter+0.65f,r*1.35f),impactAccent,thickness*0.5f);
        previous=point;
      }
    }
  }
  if(impact==3) for(int wave=0;wave<3;++wave) {
    const float p=progress-static_cast<float>(wave)*0.15f;
    if(p<0)continue;
    auto c=Mix(color,impactAccent,static_cast<float>(wave)*0.35f);
    c[3]*=1-p; ring(radius*(0.10f+0.90f*(1-(1-p)*(1-p))),c,48);
  }
  if(impact==4) for(uint32_t i=0;i<18;++i) {
    const float angle=Random(tracer.shotId,i+401)*2*pi;
    const float r=radius*(0.25f+0.75f*expansion)*(0.4f+0.6f*Random(tracer.shotId,i+701));
    surface(radial(angle,r*0.55f),radial(angle,r),Mix(color,impactAccent,Random(tracer.shotId,i+901)),thickness*0.8f);
  }
  return g;
}

void Draw(Render::DrawList &draw,std::span<const Stroke> strokes,const SDK::Matrix4x4 &matrix,int width,int height) {
  Projected(strokes,matrix,width,height,[&](SDK::Vector2 a,SDK::Vector2 b,Color color,float thickness) {
    draw.DrawLine(a.x,a.y,b.x,b.y,color.data(),thickness);
  });
}
void DrawPreview(ImDrawList &draw,float x,float y,float width,float height,const EspConfig &settings,float time) {
  if(width<=0||height<=0||!std::isfinite(time))return;
  const float progress=std::fmod(std::max(0.0f,time),1.7f)/1.7f;
  Tracer tracer; tracer.shotId=7123; tracer.start={-80,-10,-6};tracer.end={65,0,0};
  tracer.requestedEnd=tracer.end;tracer.createdAt=0;tracer.expiresAt=10;
  tracer.hasImpact=true;tracer.surfaceResolved=true;tracer.impactPosition=tracer.end;tracer.impactNormal={-1,0,0};
  tracer.impactStartedAt=0;tracer.impactFadeUntil=1;
  SDK::Matrix4x4 matrix{};
  matrix.m[0][0]=0.008f; matrix.m[0][1]=0.0037f;
  matrix.m[1][1]=0.014f;matrix.m[1][2]=0.020f;matrix.m[3][3]=1;
  auto config=settings;config.bulletTracerLife=10;config.bulletTracerImpactRadius=25;
  const auto geometry=Build(tracer,config,progress);
  draw.PushClipRect({x,y},{x+width,y+height},true);
  // A small wall grid makes the impact plane and orientation visible in the preview.
  for(int i=-2;i<=2;++i) {
    const float offset=static_cast<float>(i)*12;
    const std::array<Stroke,2> grid{{{{65,-30,offset},{65,30,offset},{0.28f,0.35f,0.46f,0.25f},1,false},
                                   {{65,offset,-30},{65,offset,30},{0.28f,0.35f,0.46f,0.25f},1,false}}};
    Projected(grid,matrix,static_cast<int>(width),static_cast<int>(height),[&](SDK::Vector2 a,SDK::Vector2 b,Color c,float w) {
      draw.AddLine({x+a.x,y+a.y},{x+b.x,y+b.y},ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],c[3]}),w);
    });
  }
  Projected(geometry.strokes,matrix,static_cast<int>(width),static_cast<int>(height),[&](SDK::Vector2 a,SDK::Vector2 b,Color c,float w) {
    draw.AddLine({x+a.x,y+a.y},{x+b.x,y+b.y},ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],c[3]}),w);
  });
  draw.PopClipRect();
}
} // namespace Features::BulletFx
