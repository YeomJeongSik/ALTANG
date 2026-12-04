#include "Effects.h"
#include "../vfx/effect_particle.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <stdexcept>
namespace altang {
namespace {
constexpr double pi=std::numbers::pi;
glm::dvec3 world(double x,double y,double height=0){return {(x-480)*.01,height,(y-300)*.01};}
int divisor(int level){if(level<0||level>2)throw std::runtime_error("EFFECT_LOD");return 1<<level;}
glm::vec4 stoneColor(const std::string& name,float alpha){static const auto colors=[](){std::map<std::string,glm::vec4,std::less<>> c;for(const auto& entry:std::initializer_list<std::pair<const char*,const char*>>{{"none","#b6c2bb"},{"fire","#e59e6c"},{"water","#85c9e3"},{"glass","#b2d6be"},{"rock","#b5a7c3"},{"ice","#d2effa"},{"electric","#f5dd77"}})c.emplace(entry.first,linearColor(entry.second));return c;}();const auto found=colors.find(name);auto color=found==colors.end()?colors.at("none"):found->second;color.a=alpha;return color;}
void arrow(std::vector<EffectVertex>& out,double x,double y,double angle,double length,double start,glm::vec4 color,bool confirmed=false){const double weight=confirmed?4:1,a=angle*pi/180;const glm::dvec3 direction(std::cos(a),0,std::sin(a)),normal(-direction.z,0,direction.x),center=world(x,y,.007),begin=center+direction*(start*.01),tip=center+direction*(length*.01),back=tip-direction*(std::sqrt(3.0)*.045*weight);effectLine(out,begin,back,color,.022*weight);effectTriangle(out,tip,back+normal*(.045*weight),back-normal*(.045*weight),color);}
}
void effectTriangle(std::vector<EffectVertex>& out,glm::dvec3 a,glm::dvec3 b,glm::dvec3 c,glm::vec4 color){if(out.size()+3>2000000)throw std::runtime_error("EFFECT_CPU_VERTEX_LIMIT");for(const auto& p:{a,b,c}){EffectVertex v;v.position={float(p.x),float(p.y),float(p.z)};v.color={color.r,color.g,color.b,color.a};out.push_back(v);}}
void effectLine(std::vector<EffectVertex>& out,glm::dvec3 a,glm::dvec3 b,glm::vec4 color,double width){const double dx=b.x-a.x,dz=b.z-a.z,length=std::hypot(dx,dz);const glm::dvec3 q(-dz/(length?length:1)*width/2,0,dx/(length?length:1)*width/2);effectTriangle(out,a+q,a-q,b+q,color);effectTriangle(out,b+q,a-q,b-q,color);}
void effectRing(std::vector<EffectVertex>& out,double x,double y,double radius,glm::vec4 color,int lod,double width,double fraction,double height){const int high=std::max(1,int(std::ceil(64*fraction))),count=high*2>10?int(std::ceil(double(high)/divisor(lod))):high;for(int i=0;i<count;i++){const double a=-pi/2+double(i)/count*2*pi*fraction,b=-pi/2+double(i+1)/count*2*pi*fraction,outer=radius+width*50,inner=radius-width*50;const auto p0=world(x+std::cos(a)*inner,y+std::sin(a)*inner,height),p1=world(x+std::cos(a)*outer,y+std::sin(a)*outer,height),p2=world(x+std::cos(b)*outer,y+std::sin(b)*outer,height),p3=world(x+std::cos(b)*inner,y+std::sin(b)*inner,height);effectTriangle(out,p0,p1,p2,color);effectTriangle(out,p0,p2,p3,color);}}
void effectDisk(std::vector<EffectVertex>& out,double x,double y,double radius,glm::vec4 color,int lod,double height){const auto center=world(x,y,height);const int count=64/divisor(lod);for(int i=0;i<count;i++){const double a=i*pi*2/count,b=(i+1)*pi*2/count;effectTriangle(out,center,world(x+std::cos(a)*radius,y+std::sin(a)*radius,height),world(x+std::cos(b)*radius,y+std::sin(b)*radius,height),color);}}
void effectStatus(std::vector<EffectVertex>& out,const Json& u,double maxHP,bool actor,int lod){
    const double x=u.at("x"),y=u.at("y"),radius=u.at("r");
    const double r=radius+std::max(9.0,radius*.35);
    effectRing(out,x,y,r,linearColor("#edf4e5",.30f),lod,.02);
    effectRing(out,x,y,r,linearColor(u.at("side")=="P"?"#35577e":"#b25265",.9f),lod,actor?.05:.03,std::clamp(u.at("hp").get<double>()/maxHP,0.0,1.0),.004);
    if(!u.at("shock").is_null())effectRing(out,x,y,r+9,linearColor("#f2cc4d",.85f),lod,.018);
    if(!u.at("corrosion").is_null()){
        const bool full=u.at("corrosion").at("tier")==2;
        const double width=full?.047:.035;
        effectRing(out,x,y,r+5,linearColor("#233344",.92f),lod,width+.021);
        effectRing(out,x,y,r+5,vfx::glassCorrosionTint(full),lod,width,1.0,.005);
    }
}
void effectWedge(std::vector<EffectVertex>& out,double x,double y,double angle,double error,double inner,double outer,glm::vec4 color,int lod){if(error==0)return;const double e=error*pi/180,a=angle*pi/180;const int count=std::max(1,int(std::ceil(error/2)));auto point=[&](int index,int segments,double radius){const double t=a-e+2*e*index/segments;return world(x+std::cos(t)*radius,y+std::sin(t)*radius,.004);};
    if(lod>0&&count*2>10){const int target=int(std::ceil(double(count*2)/divisor(lod))),outerSegments=int(std::ceil(target/2.0)),innerSegments=target/2;int o=0,i=0;while(o<outerSegments||i<innerSegments){if(i==innerSegments||(o<outerSegments&&double(o+1)/outerSegments<=double(i+1)/innerSegments)){effectTriangle(out,point(i,innerSegments,inner),point(o,outerSegments,outer),point(o+1,outerSegments,outer),color);++o;}else{effectTriangle(out,point(i,innerSegments,inner),point(o,outerSegments,outer),point(i+1,innerSegments,inner),color);++i;}}return;}
    for(int i=0;i<count;i++){const auto p0=point(i,count,inner),p1=point(i,count,outer),p2=point(i+1,count,outer),p3=point(i+1,count,inner);effectTriangle(out,p0,p1,p2,color);effectTriangle(out,p0,p2,p3,color);}
}
EffectGeometry buildEffects(const Json& state,std::span<const EffectSample> events,const SceneView& view,int width,int height,const ModelAsset& fallingMesh,EffectLods& lods,bool cinematic,bool reduced){
    EffectGeometry g;g.ground.reserve(4096);g.aim.reserve(128);g.particles.reserve(4096);g.additive.reserve(4096);std::set<EffectLods::key_type> used;
    auto unit=[&](int id)->const Json*{for(const auto& u:state.at("units"))if(u["id"]==id)return &u;return nullptr;};
    auto level=[&](const Json& e){const auto* owner=unit(e.value("owner",e.value("id",0)));const auto key=owner?EffectLods::key_type{0,owner->value("nativeIncarnation",std::uint64_t(owner->value("id",0)))}:EffectLods::key_type{1,e.value("nativeSequence",0ull)};used.insert(key);const auto& descriptor=owner?*owner:e;auto matrix=descriptor.contains("r")?stoneModel(descriptor):stoneModel(Json{{"r",20},{"x",descriptor.value("x",0.0)},{"y",descriptor.value("y",0.0)}});const double diameter=projectedStoneDiameter(view,width,height,matrix);const double scale=double(height)/1080,enter=72*scale,exit=88*scale;int& previous=lods[key];if(previous==2)previous=diameter>exit?0:diameter>exit*.5?1:2;else if(previous==1)previous=diameter<enter*.5?2:diameter>exit?0:1;else previous=diameter<enter*.5?2:diameter<enter?1:0;return previous;};
    const auto eye = glm::dvec3(view.eye);
    const double electricClock = state.value("visualClock",state.value("clock",0.0));
    std::set<std::size_t> pendingElectric;
    for (const auto& sample : events) {
        if (!sample.payload || sample.payload->value("kind","") != "electric-relay") continue;
        const auto& relay = *sample.payload;
        if (vfx::electricRelayReveal(relay,sample.age) < 1.0) pendingElectric.insert(relay.at("otherId").get<std::size_t>());
        const auto* target = unit(relay.at("otherId"));
        if (!target) continue;
        const auto* source = unit(relay.at("id"));
        const auto& origin = source ? *source : relay;
        const auto from = world(origin.at("x"),origin.at("y"),.16);
        const auto to = world(target->at("x"),target->at("y"),.16);
        vfx::electricCord(from,to,sample.age,relay.at("id"),vfx::electricRelayReveal(relay,sample.age),
            [&](glm::dvec3 a,glm::dvec3 b){
                vfx::electricRibbon(g.additive,a,b,eye,.019,vfx::electricRelayOpacity(relay,sample.age));
            });
    }
    for (const auto& u : state.at("units")) {
        effectStatus(g.status,u,u.at("maxHP").get<double>(),state["actorId"]==u["id"],level(u));
        vfx::appendGlassCorrosion(g.particles,fallingMesh,u,reduced);
        if (!u.at("shock").is_null() && !pendingElectric.contains(u.at("id").get<std::size_t>())) {
            vfx::appendDirectElectric(g.additive,u,eye,electricClock);
        }
    }
    if (state.contains("magneticFields")) {
        for (const auto& field : state.at("magneticFields")) {
            const auto& points = field.at("points");
            const auto start = world(points[0].at("x"),points[0].at("y"),.09);
            const auto end = world(points[1].at("x"),points[1].at("y"),.09);
            vfx::electricCord(start,end,electricClock,field.at("seed"),1.0,[&](glm::dvec3 from,glm::dvec3 to){
                vfx::electricRibbon(g.magneticLinks,from,to,eye,.016,.86f);
            });
        }
    }
    const auto& effects = state.at("effects");
    std::set<std::size_t> fireTrailOwners;
    for (const auto& e : effects) {
        if (e.value("kind","") == "fire-trail") fireTrailOwners.insert(e.at("id").get<std::size_t>());
    }
    for (const auto& e : effects) {
        const auto kind = e.value("kind","");
        if (kind == "trail") {
            const bool ice = e.value("mat","") == "ice";
            if (!ice && fireTrailOwners.contains(e.at("owner").get<std::size_t>())) continue;
            const auto color = ice ? linearColor("#8bd8ee",.62f) : linearColor("#77351c",.38f);
            effectLine(g.ground,world(e.value("x",0.0),e.value("y",0.0),.003),
                       world(e.value("x2",0.0),e.value("y2",0.0),.003),color,vfx::fireTrailWidth);
        } else if (kind == "ice-zone") {
            const auto* owner = unit(e.value("owner",0));
            const auto& center = owner ? *owner : e;
            const int lod = level(e);
            effectDisk(g.ground,center.value("x",0.0),center.value("y",0.0),e.value("value",0.0),linearColor("#87dcee",.10f),lod);
            effectRing(g.ground,center.value("x",0.0),center.value("y",0.0),e.value("value",0.0),linearColor("#87dcee",.65f),lod);
        }
    }
    for(const auto& sample:events){if(!sample.payload)continue;const auto& e=*sample.payload;const auto kind=e.value("kind","");
        if (kind == "electric-relay") continue;
        if (kind == "stone-shield") {
            const auto* owner = unit(e.at("id"));
            vfx::appendStoneShield(g, owner ? *owner : e, e, sample.age);
            continue;
        }
        if (kind == "fire-trail" || kind == "fire-strike") {
            const double remainingHeight = kind == "fire-strike" ? vfx::fireStrikeHeight(sample.age,e.at("duration"))
                                                        : e.at("remainingHeight").get<double>();
            vfx::appendFireTrail(g,view,e,sample.age,remainingHeight);
            continue;
        }
        if (kind == "water-wave") {
            vfx::appendWaterWave(g,view,e,sample.age);
            continue;
        }
        if (kind == "water-push") {
            vfx::appendWaterPush(g,e,sample.age);
            continue;
        }
        if (kind == "water-heal") {
            const auto* target = unit(e.at("id"));
            const auto& center = target ? *target : e;
            vfx::appendWaterHeal(g,center.at("x"),center.at("y"),e.at("r"),sample.age,e.at("duration"));
            continue;
        }
        if (kind == "fire-pillar-rim" || kind == "fire-pillar") {
            const double age = kind == "fire-pillar-rim" ? -1.0 : sample.age;
            vfx::appendFirePillar(g,view,e.at("x"),e.at("y"),e.at("r"),age,e.value("duration",0.0));
            continue;
        }
        if(kind=="contact"){
            const auto origin=world(e.value("x",0.),e.value("y",0.),.015);
            vfx::appendContactBurst(g.additive,g.particleCount,view.particleLimit,origin,glm::dvec3(view.eye),
                                    glm::dvec3(e.value("vx",0.),0,e.value("vy",0.)),sample.age);
            continue;
        }
        if(kind=="trail"||kind=="ice-zone"||kind=="number"||kind=="ability"||kind=="hand"||kind=="launch"||kind=="active")continue;const double duration=kind=="boss-burst"?1.2:kind=="out"||kind=="break"?.8:.6,age=std::max(sample.age,state.value("clock",0.0)-e.value("at",0.0)),t=std::clamp(age/duration,0.0,1.0);if(t>=1)continue;const double x=e.value("x",0.0),y=e.value("y",0.0),radius=e.value("r",20.0);const int lod=level(e);
        if(kind=="range"){const auto* owner=unit(e.value("owner",e.value("id",0)));const auto& center=owner?*owner:e;const auto hex=e.value("mat","")=="water"?"#18749c":"#c44d24";effectDisk(g.ground,center.value("x",x),center.value("y",y),e.value("value",0.0),linearColor(hex,float(.10*(1-t))),lod);effectRing(g.ground,center.value("x",x),center.value("y",y),e.value("value",0.0),linearColor(hex,float(.65*(1-t))),lod);continue;}
        if(kind=="out"){const auto origin=world(x+(x-std::clamp(x,48.0,912.0))*t*2,y+(y-std::clamp(y,48.0,552.0))*t*2,-t*t*.8);const double r=radius*.01*(1-t*.6);const auto color=stoneColor(e.value("mat","none"),float(1-t));for(std::size_t i=0;i<fallingMesh.indices.size();i+=3){glm::dvec3 points[3];for(int c=0;c<3;c++){const auto& p=fallingMesh.vertices[fallingMesh.indices[i+c]].position;points[c]=origin+glm::dvec3(p[0],p[1],p[2])*r;}effectTriangle(g.particles,points[0],points[1],points[2],color);}}
        if(kind=="out"||kind=="break"||kind=="boss-burst"){const int count=kind=="out"?18:kind=="boss-burst"?90:48;for(int i=0;i<count&&g.particleCount<view.particleLimit;i++){auto random=[&](int k){const double n=std::sin(e.value("id",1)*127.1+e.value("at",0.0)*97.31+k*311.7)*43758.5453;return n-std::floor(n);};const double a=i*pi*2/count+random(i)*.3,travel=radius*(kind=="boss-burst"?5:3)*(1-std::exp(-4*t)),h=kind=="out"?-.9*t*t:std::sin(pi*t)*.5,q=radius*.0018*(1-t*.6);const auto position=world(x+std::cos(a)*travel,y+std::sin(a)*travel,h);const auto color=stoneColor(e.value("mat","none"),float(std::sin(pi*t)*(i%3==0?.5:.95)));auto& target=i%3==0?(kind=="out"?g.outside:g.particles):(kind=="out"?g.outsideAdditive:g.additive);if(i%3==0)effectLine(target,position-glm::dvec3(q,0,q),position+glm::dvec3(q,0,q),color,q*2);else effectLine(target,position-glm::dvec3(std::cos(a)*q*7,0,std::sin(a)*q*7),position+glm::dvec3(std::cos(a)*q,0,std::sin(a)*q),color,q);++g.particleCount;}if(kind=="boss-burst"){effectRing(g.ground,x,y,radius*(1+t*6),stoneColor(e.value("mat","none"),float(1-t)),lod,.06);effectRing(g.ground,x,y,radius*(1+t*4),linearColor("#fff4cf",float(1-t)),lod,.03);}continue;}
        if(kind=="spark"){for(int i=0;i<4;i++){const double a=i*pi/2;effectLine(g.additive,world(x+std::cos(a)*(radius+3),y+std::sin(a)*(radius+3),.08),world(x+std::cos(a+.25)*(radius+20+t*12),y+std::sin(a+.25)*(radius+20+t*12),.18),linearColor("#f2cc4d",float(1-t)),.02);}continue;}
        effectRing(g.ground,x,y,10+t*20,linearColor("#fff",float(1-t)),lod,.02);
    }
    const auto* actor=state.at("actorId").is_null()?nullptr:unit(state["actorId"].get<int>());if(actor&&!cinematic&&(state["phase"]=="prepare"||state["phase"]=="aim"||state["phase"]=="ai")&&state.contains("nativeView")&&!state["nativeView"]["aim"].is_null()){const auto& display=state["nativeView"];const auto& range=display["aim"];const double x=actor->value("x",0.0),y=actor->value("y",0.0),radius=display.value("abilityRadius",0.0);const int lod=level(*actor);if(radius)effectRing(g.ground,x,y,radius,linearColor(actor->value("mat","")=="ice"?"#87dcee":actor->value("mat","")=="water"?"#176d92":"#a54426",.7f),lod,.015);const auto hex=actor->value("side","")=="P"?"#35577e":"#b25265";const double start=range.value("startRadius",0.0),length=start+48+state.value("power",.5)*80;effectWedge(g.aim,x,y,state.value("angle",270.0),range.value("angleError",0.0),start,range.value("maxRadius",length),linearColor(hex,.19f),lod);arrow(g.aim,x,y,state.value("angle",270.0),length,start,linearColor(hex,.5f));}
    if(!cinematic&&state.contains("shot")&&!state["shot"].is_null()){const auto& shot=state["shot"];double age=state.value("clock",0.0)-shot.at("at").get<double>();for(const auto& sample:events)if(sample.payload&&sample.payload->value("kind","")=="launch"&&sample.payload->value("at",-1.0)==shot.at("at").get<double>())age=std::max(age,sample.age);if(age<.45){const auto old=state.value("actorBefore",Json(nullptr));const double radius=old.is_object()?old.value("r",20.0):20,start=radius+std::max(9.0,radius*.35)+6;const auto side=old.is_object()?old.value("side","P"):state.value("lastSide","P");arrow(g.aim,shot.at("x"),shot.at("y"),shot.at("angle"),start+48+shot.at("power").get<double>()*80,start,linearColor(side=="P"?"#35577e":"#b25265",.8f),true);}}
    std::erase_if(lods,[&](const auto& item){return !used.contains(item.first);});const auto count=g.ground.size()+g.aim.size()+g.status.size()+g.particles.size()+g.additive.size()+g.magneticLinks.size()+g.outside.size()+g.outsideAdditive.size();if(count>2000000)throw std::runtime_error("EFFECT_CPU_VERTEX_LIMIT");return g;
}
}
