#include "Game2D.h"
#include "../vfx/effect_particle.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <deque>

namespace altang {
namespace {
constexpr double pi=std::numbers::pi;
using Point=glm::dvec2;
glm::dvec3 world(Point p){return {(p.x-480)*.01,0,(p.y-300)*.01};}
Point point(const Json& value){return {value.value("x",0.0),value.value("y",0.0)};}
Point polar(double angle,double radius){return {std::cos(angle)*radius,std::sin(angle)*radius};}
double ease(double t){t=std::clamp(t,0.0,1.0);return t*t*(3-2*t);}
double fade(double t){return ease(t/.08)*(1-ease(t));}
glm::vec4 color(std::string_view hex,double alpha=1){return linearColor(hex,float(alpha));}
const char* team(const Json& unit){return unit.value("side","")=="P"?"#35577e":"#b25265";}
std::array<const char*,3> colors(const Json& unit){
    const auto mat=unit.value("mat","none");
    if(mat=="fire")return {"#fff0d9","#e59e6c","#ac4227"};
    if(mat=="water")return {"#effaff","#85c9e3","#266686"};
    if(mat=="glass")return {"#f1fff5","#b2d6be","#427153"};
    if(mat=="rock")return {"#fff2ff","#b5a7c3","#665074"};
    if(mat=="ice")return {"#f7feff","#d2effa","#92c9e0"};
    if(mat=="electric")return {"#fffbe4","#f5dd77","#b6932e"};
    return {"#fff","#b6c2bb","#46594b"};
}
struct StoneSample {Point point;glm::vec4 tint;};
struct StoneSurface {double radius,alpha;std::string_view shade;std::vector<StoneSample> samples;};
const std::vector<StoneSample>& stoneSurface(double radius,double alpha,const std::array<const char*,3>& shades){
    // Bound derived CPU data independently of document/Undo lifetime (about 3 MiB per render thread).
    thread_local std::deque<StoneSurface> cache;
    for(const auto& entry:cache)if(entry.radius==radius&&entry.alpha==alpha&&entry.shade==shades[0])return entry.samples;
    StoneSurface entry{radius,alpha,shades[0],{}};entry.samples.reserve(80*12*6);
    const auto a=color(shades[0],alpha),b=color(shades[1],alpha),c=color(shades[2],alpha);
    const Point focus(-radius*.35,-radius*.4);const double inner=1,dr=radius-inner,A=glm::dot(focus,focus)-dr*dr;
    for(int ring=0;ring<12;ring++)for(int i=0;i<80;i++){
        const Point p0=polar(i*2*pi/80,radius*ring/12),p1=polar(i*2*pi/80,radius*(ring+1)/12),p2=polar((i+1)*2*pi/80,radius*(ring+1)/12),p3=polar((i+1)*2*pi/80,radius*ring/12);
        for(const auto& p:{p0,p1,p2,p0,p2,p3}){
            const auto delta=p-focus;const double B=2*(glm::dot(delta,focus)-inner*dr),C=glm::dot(delta,delta)-inner*inner;
            const double d=std::max(0.0,B*B-4*A*C),t=std::clamp((-B-std::sqrt(d))/(2*A),0.0,1.0);
            entry.samples.push_back({p,t<.45?glm::mix(a,b,float(t/.45)):glm::mix(b,c,float((t-.45)/.55))});
        }
    }
    cache.push_back(std::move(entry));if(cache.size()>16)cache.pop_front();return cache.back().samples;
}
struct Canvas {
    std::vector<EffectVertex> vertices;double pixelScale{1};
    void triangle(Point a,Point b,Point c,glm::vec4 tint){effectTriangle(vertices,world(a),world(b),world(c),tint);}
    void gradient(Point a,Point b,Point c,glm::vec4 ca,glm::vec4 cb,glm::vec4 cc){
        const auto base=vertices.size();triangle(a,b,c,ca);
        vertices[base+1].color={cb.r,cb.g,cb.b,cb.a};vertices[base+2].color={cc.r,cc.g,cc.b,cc.a};
    }
    void line(Point a,Point b,glm::vec4 tint,double width=1){effectLine(vertices,world(a),world(b),tint,width*.01);}
    void rect(Point a,Point b,glm::vec4 tint){triangle(a,{b.x,a.y},b,tint);triangle(a,b,{a.x,b.y},tint);}
    void arc(Point center,double radius,glm::vec4 tint,double width=1,double start=0,double end=2*pi,double dash=0,double gap=0,double rotation=0,double stretch=1){
        if(radius<=0||width<=0||end<=start)return;
        const double feather=std::min(width/2,.5/pixelScale),inner=std::max(0.0,radius-width/2),outer=radius+width/2;
        auto clear=tint;clear.a=0;const double cosine=std::cos(rotation),sine=std::sin(rotation);
        auto position=[&](double a,double r){auto p=polar(a,r);p.x*=stretch;return center+Point(p.x*cosine-p.y*sine,p.x*sine+p.y*cosine);};
        const bool closed=std::abs(end-start-2*pi)<1e-9,joined=closed&&dash>0&&std::fmod((end-start)*radius,dash+gap)<dash;
        auto strip=[&](double from,double to,bool caps){
            const double cap=caps?.5/(radius*pixelScale):0,lo=joined&&from==start?0:cap,hi=joined&&to==end?0:cap;
            std::vector<double> angles{from-lo,from+lo,to-hi,to+hi};if(to-from<lo+hi)angles.push_back((from+to)/2);
            const int count=std::max(1,int(std::ceil((to-from)*std::max(16.0,radius)*std::max(1.0,pixelScale)/2)));
            for(int i=1;i<count;i++)angles.push_back(std::lerp(from,to,double(i)/count));
            std::sort(angles.begin(),angles.end());angles.erase(std::unique(angles.begin(),angles.end()),angles.end());
            auto coverage=[&](double a){return float(std::clamp(std::min(lo?(a-from+lo)/(2*lo):1.0,hi?(to+hi-a)/(2*hi):1.0),0.0,1.0));};
            for(std::size_t i=1;i<angles.size();i++){
                const double a=angles[i-1],d=angles[i];const float ca=coverage(a),cb=coverage(d);
                auto band=[&](double lo,double hi,glm::vec4 low,glm::vec4 high){
                    auto la=low,ha=high,lb=low,hb=high;la.a*=ca;ha.a*=ca;lb.a*=cb;hb.a*=cb;
                    const auto p0=position(a,lo),p1=position(a,hi),p2=position(d,hi),p3=position(d,lo);
                    gradient(p0,p1,p2,la,ha,hb);gradient(p0,p2,p3,la,hb,lb);
                };
                band(std::max(0.0,inner-feather),inner+feather,clear,tint);
                band(inner+feather,outer-feather,tint,tint);
                band(outer-feather,outer+feather,tint,clear);
            }
        };
        if(dash>0){for(double a=start;a<end;a+=(dash+gap)/radius)strip(a,std::min(end,a+dash/radius),true);}
        else strip(start,end,end-start<2*pi-1e-9);
    }
    void disk(Point center,double radius,glm::vec4 tint){
        if(radius<=0)return;
        const int count=std::max(16,int(std::ceil(2*pi*radius/3)));
        for(int i=0;i<count;i++)triangle(center,center+polar(i*2*pi/count,radius),center+polar((i+1)*2*pi/count,radius),tint);
    }
    void stone(Point center,double radius,const Json& unit,double alpha=1,bool stretch=false){
        if(radius<=0||alpha<=0)return;
        const auto shades=colors(unit);
        const double vx=unit.value("vx",0.0),vy=unit.value("vy",0.0),speed=std::hypot(vx,vy),angle=stretch&&speed>6?std::atan2(vy,vx):0,scale=stretch&&speed>6?1+std::min(.25,speed/3000):1;
        auto transform=[&](Point p){p.x*=scale;return center+Point(p.x*std::cos(angle)-p.y*std::sin(angle),p.x*std::sin(angle)+p.y*std::cos(angle));};
        constexpr int slices=80,rings=12;
        if(vertices.size()+slices*rings*6>2000000)throw std::runtime_error("NATIVE_2D_VERTEX_LIMIT");
        for(const auto& sample:stoneSurface(radius,alpha,shades)){
            const auto position=world(transform(sample.point));const auto rgb=sample.tint;EffectVertex v;
            v.position={float(position.x),0,float(position.z)};v.color={rgb.r,rgb.g,rgb.b,rgb.a};vertices.push_back(v);
        }
        const auto outline=color(unit.value("side","")=="P"?"#35577e":"#9d392b",alpha);
        const bool enemy=unit.value("side","")=="E";arc(center,radius,outline,2,0,2*pi,enemy?4:0,enemy?3:0,angle,scale);
    }
};
void appendClipped(Canvas& c,const Canvas& source){
    // Clip triangles in logical space so the renderer can preserve painter order.
    for(std::size_t i=0;i<source.vertices.size();i+=3){
        std::vector<Point> polygon;for(int k=0;k<3;k++){const auto& p=source.vertices[i+k].position;polygon.push_back({p[0]*100+480,p[2]*100+300});}
        for(int edge=0;edge<4&&!polygon.empty();edge++){
            const int axis=edge/2;const double bound=edge==0?48:edge==1?912:edge==2?48:552;const bool lower=edge%2==0;std::vector<Point> clipped;
            auto inside=[&](Point p){return lower?p[axis]>=bound:p[axis]<=bound;};
            for(std::size_t k=0;k<polygon.size();k++){const auto a=polygon[k],b=polygon[(k+1)%polygon.size()];if(inside(a))clipped.push_back(a);if(inside(a)!=inside(b))clipped.push_back(a+(b-a)*((bound-a[axis])/(b[axis]-a[axis])));}
            polygon.swap(clipped);
        }
        const auto& tint=source.vertices[i].color;for(std::size_t k=1;k+1<polygon.size();k++)c.triangle(polygon[0],polygon[k],polygon[k+1],{tint[0],tint[1],tint[2],tint[3]});
    }
}
void arrow(Canvas& c,Point center,double angle,double power,glm::vec4 tint,double start,double error,bool confirmed=false){
    const double a=angle*pi/180,tip=start+48+power*80,half=(error>0?std::min(5.0,std::max(.5,tip*std::sin(error*pi/180)*.45)):4)*(confirmed?4:1),length=std::sqrt(3.0)*half;
    const auto end=center+polar(a,tip),back=end-polar(a,length),normal=polar(a+pi/2,half);
    tint.a*=confirmed?.8f:.5f;c.line(center+polar(a,start),back,tint,confirmed?8.8:2.2);c.triangle(end,back+normal,back-normal,tint);
}
struct HandShape {std::vector<Point> path;std::vector<std::array<std::size_t,3>> indices;};
const HandShape& handShape(){
    static const auto path=[](){
        std::vector<Point> p={{-5,30},{-5,5}};
        auto curve=[&](Point b,Point c,Point d){const auto a=p.back();for(int i=1;i<=8;i++){const double t=i/8.0,u=1-t;p.push_back(a*u*u*u+b*3.0*u*u*t+c*3.0*u*t*t+d*t*t*t);}};
        curve({-5,-3},{5,-3},{5,5});p.push_back({5,24});curve({10,19},{16,23},{16,28});curve({22,23},{28,28},{28,33});curve({34,29},{39,33},{39,39});p.push_back({39,52});curve({39,61},{34,66},{30,70});
        p.insert(p.end(),{{30,77},{4,77},{4,69}});curve({-1,65},{-8,55},{-14,46});curve({-21,37},{-16,31},{-9,38});p.push_back({-5,42});return p;
    }();
    static const auto indices=[](){
        auto cross=[](Point a,Point b,Point c){const auto u=b-a,v=c-a;return u.x*v.y-u.y*v.x;};
        std::vector<std::size_t> remaining;for(std::size_t i=0;i<path.size();i++)remaining.push_back(i);
        double area=0;for(std::size_t i=0;i<path.size();i++){const auto a=path[i],b=path[(i+1)%path.size()];area+=a.x*b.y-a.y*b.x;}
        const double direction=area>0?1:-1;std::vector<std::array<std::size_t,3>> triangles;
        while(remaining.size()>2){
            bool found=false;
            for(std::size_t i=0;i<remaining.size();i++){
                const auto a=remaining[(i+remaining.size()-1)%remaining.size()],b=remaining[i],d=remaining[(i+1)%remaining.size()];
                if(cross(path[a],path[b],path[d])*direction<=1e-10)continue;
                bool inside=false;
                for(auto k:remaining)if(k!=a&&k!=b&&k!=d&&cross(path[a],path[b],path[k])*direction>=0&&cross(path[b],path[d],path[k])*direction>=0&&cross(path[d],path[a],path[k])*direction>=0){inside=true;break;}
                if(inside)continue;triangles.push_back({a,b,d});remaining.erase(remaining.begin()+i);found=true;break;
            }
            if(!found)throw std::runtime_error("NATIVE_HAND_POLYGON");
        }
        return triangles;
    }();
    static const HandShape shape{path,indices};return shape;
}
void hand(Canvas& c,const Json& e,double t,bool reduced){
    const double angle=std::atan2(e.value("vy",0.0),e.value("vx",1.0)==0?1:e.value("vx",1.0));
    const double press=reduced?0:std::sin(pi*std::clamp(t/.38,0.0,1.0)),recoil=reduced?0:std::max(0.0,(t-.38)/.62);
    const auto origin=point(e)-polar(angle,e.value("r",20.0)+12+(reduced?0:24*(1-press)+recoil*42));
    const double scale=1.1-press*.08,rotation=angle+pi/2;
    auto transform=[&](Point p){return origin+Point(p.x*std::cos(rotation)-p.y*std::sin(rotation),p.x*std::sin(rotation)+p.y*std::cos(rotation))*scale;};
    const auto& shape=handShape();const auto& path=shape.path;const auto& indices=shape.indices;
    const auto fill=color("#fff",(1-t)*.96),stroke=color("#172019",(1-t)*.96);
    for(const auto& triangle:indices)c.triangle(transform(path[triangle[0]]),transform(path[triangle[1]]),transform(path[triangle[2]]),fill);
    for(std::size_t i=0;i<path.size();i++)c.line(transform(path[i]),transform(path[(i+1)%path.size()]),stroke,2.5*scale);
    for(const auto& line:std::array<std::pair<Point,Point>,4>{{{{5,31},{5,46}},{{16,34},{16,49}},{{28,39},{28,54}},{{5,70},{29,70}}}})c.line(transform(line.first),transform(line.second),stroke,2.5*scale);
    if(!reduced&&press>.3)for(int i=0;i<16;i++)c.line(transform(Point(0,-7)+polar(pi+i*pi/16,5+press*9)),transform(Point(0,-7)+polar(pi+(i+1)*pi/16,5+press*9)),color("#fff",(1-t)*.96*.6),2*scale);
}
void fragments(Canvas& c,const Json& e,double t,bool out){
    const auto center=point(e);const double radius=e.value("r",20.0),normal=out?std::atan2(center.y-std::clamp(center.y,48.0,552.0),center.x-std::clamp(center.x,48.0,912.0)):0;
    const auto shades=colors(e);
    auto random=[&](int i){const double n=std::sin(e.value("id",0)*127.1+i*311.7)*43758.5453;return n-std::floor(n);};
    for(int i=0;i<26;i++){
        if(out&&i>=8&&i<16)continue;
        const bool dust=i>=16;const double angle=out?normal+(random(i)-.5)*pi*1.3:random(i)*2*pi,spread=radius*(.8+random(i+30)*2.4)*(1-std::exp(-3*t));
        const auto p=center+polar(angle,spread)+polar(normal,out?radius*t:0)+Point(0,radius*2.2*t*t);
        const double size=radius*(dust?.045:.13+random(i+60)*.16)*(1-t*.55);const auto tint=color(shades[dust?1:i%3],fade(t)*(dust?.4:.95));
        if(dust)c.disk(p,size*(1+t*3),tint);
        else{
            const double rotation=angle+(random(i+90)-.5)*t*7;
            const std::array<Point,5> shape={Point(-1,-.5),Point(.3,-.85),Point(1,.15),Point(.15,.75),Point(-.7,.4)};
            std::array<Point,5> polygon;for(int k=0;k<5;k++){const auto q=shape[k]*size;polygon[k]=p+Point(q.x*std::cos(rotation)-q.y*std::sin(rotation),q.x*std::sin(rotation)+q.y*std::cos(rotation));}
            for(int k=1;k<4;k++)c.triangle(polygon[0],polygon[k],polygon[k+1],tint);
            for(int k=0;k<5;k++)c.line(polygon[k],polygon[(k+1)%5],color(shades[2],fade(t)*.95),.65);
            c.line(polygon[0],polygon[1],color(shades[0],fade(t)*.95*.45),.65);
        }
    }
    for(int i=0;i<22;i++){
        const double angle=out?normal+(random(i+120)-.5)*pi*1.65:i*2*pi/22+random(i+120)*.2,reach=radius*(2.3+random(i+150)*2.8),previous=std::max(0.0,t-.04-random(i+180)*.07);
        auto position=[&](double age){return center+polar(angle,reach*(1-std::exp(-4*age)))+polar(normal,out?radius*age:0)+Point(0,radius*2.7*age*age);};
        const double size=radius*(.04+random(i+210)*.035)*(1-t*.65);const auto tint=color(shades[1],fade(t)*(.8+random(i+240)*.2));c.line(position(previous),position(t),tint,size);c.disk(position(t),size*.65,tint);
    }
}
}
std::vector<EffectVertex> gameHandSprite(){
    const auto& shape=handShape();Canvas c;
    for(const auto& triangle:shape.indices)c.triangle(shape.path[triangle[0]],shape.path[triangle[1]],shape.path[triangle[2]],color("#fff"));
    for(std::size_t i=0;i<shape.path.size();i++)c.line(shape.path[i],shape.path[(i+1)%shape.path.size()],color("#223026"),3);
    // Match the original 128x64 billboard sprite's scale and centered origin.
    for(auto& vertex:c.vertices){const double x=vertex.position[0]*100+480,y=vertex.position[2]*100+300;vertex.position={float(52+x*.58-64),float(7+y*.58-32),0};}
    return std::move(c.vertices);
}
BoardViewport visibleBoardViewport(double width,double height,double dockHeight,double ratio,bool fullscreen){
    if(!std::isfinite(width)||!std::isfinite(height)||!std::isfinite(dockHeight)||!std::isfinite(ratio)||width<=0||height<=0||dockHeight<0||ratio<=0)throw std::runtime_error("NATIVE_BOARD_VIEWPORT");
    const double reserve=(.85*dockHeight+.02*height/ratio)*ratio;
    const double scale=std::min(width/960,std::max(1.0,height-reserve)/600)*(fullscreen&&width/ratio>=1800?.82:1);
    return {scale,(width-960*scale)/2,(height-600*scale)/2};
}
SceneView game2DView(int width,int height,double scale,double x,double y,glm::vec4 background){
    if(width<1||height<1||!std::isfinite(scale)||scale<=0||scale>64||!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>100000||std::abs(y)>100000)throw std::runtime_error("NATIVE_2D_VIEWPORT");
    SceneView view;view.span=float(width/scale*.01);view.target=glm::vec3(world({(width*.5-x)/scale,(height*.5-y)/scale}));view.eye=view.target+glm::vec3(0,15,0);view.shadow=false;view.background=background;return view;
}
namespace {const std::vector<EffectVertex>& boardBackground(){
    static const auto board=[](){Canvas fixed;
        fixed.rect({48,48},{912,552},color("#d3bc9c"));
    for(const auto& edge:std::array<std::pair<Point,Point>,4>{{{{48,48},{912,48}},{{912,48},{912,552}},{{912,552},{48,552}},{{48,552},{48,48}}}})fixed.line(edge.first,edge.second,color("#9e8466"),2);
    for(int y=60;y<552;y+=22){Point old(48,y);for(int i=1;i<=40;i++){const double t=i/40.0,u=1-t;const Point p=u*u*u*Point(48,y)+3*u*u*t*Point(300,y-7)+3*u*t*t*Point(600,y+9)+t*t*t*Point(912,y-3);fixed.line(old,p,color("#b39a79",80.0/255));old=p;}}
    for(int x=48;x<912;x+=17)fixed.line({x,300},{std::min(x+8,912),300},color("#8e775b",112.0/255));
        return std::move(fixed.vertices);
    }();
    return board;
}}
std::size_t game2DBackgroundVertices(){return boardBackground().size();}
std::vector<EffectVertex> game2DGeometry(const Json& state,std::span<const EffectSample> events,bool reduced,bool cinematic,std::vector<EffectVertex> reuse,double pixelScale){
    if(!std::isfinite(pixelScale)||pixelScale<=0)throw std::runtime_error("NATIVE_2D_PIXEL_SCALE");
    Canvas c;c.pixelScale=pixelScale;c.vertices=std::move(reuse);c.vertices.clear();c.vertices.reserve(150000);
    const auto& board=boardBackground();c.vertices.insert(c.vertices.end(),board.begin(),board.end());
    const auto& units=state.at("units");const Json* actor=nullptr;
    auto find=[&](const Json& id)->const Json*{for(const auto& u:units)if(u.at("id")==id)return &u;return nullptr;};
    if(!state.at("actorId").is_null())actor=find(state.at("actorId"));
    auto age=[&](const Json& e){double result=std::max(0.0,state.value("clock",0.0)-e.value("at",0.0));for(const auto& sample:events)if(sample.payload&&sample.payload->value("nativeSequence",0ull)==e.value("nativeSequence",0ull))result=std::max(result,sample.age);return result;};
    const double electricClock=state.value("visualClock",state.value("clock",0.0));
    const auto cord=[&](Canvas& layer,Point from,Point to,double time,double seed,double reveal,double opacity){
        vfx::electricCord(world(from),world(to),time,seed,reveal,[&](glm::dvec3 a,glm::dvec3 b){
            const Point start(a.x*100+480,a.z*100+300),end(b.x*100+480,b.z*100+300);
            layer.line(start,end,color("#7865ff",opacity*.45),3);
            layer.line(start,end,color("#b4ccff",opacity),1.4);
        });
    };
    Canvas magnetic;
    if(state.contains("magneticFields"))for(const auto& field:state.at("magneticFields")){
        const auto& points=field.at("points");
        cord(magnetic,point(points[0]),point(points[1]),electricClock,field.at("seed"),1.0,.86);
    }
    for(const auto& e:state.at("effects")){
        const auto kind=e.value("kind","");if(kind=="ability"||kind=="number"||kind=="fire-trail")continue;
        const auto p=point(e);const double radius=e.value("r",20.0),t=std::clamp(age(e)/(kind=="boss-burst"?1.2:kind=="out"||kind=="break"?.8:.6),0.0,1.0);
        const auto* owner=find(e.value("owner",e.value("id",Json(0))));const auto center=owner?point(*owner):p;
        if(kind=="hand"){if(t<1)hand(c,e,t,reduced);}
        else if(kind=="ice-zone"){c.disk(center,e.value("value",0.0),color("#8bd8ee",36.0/255));c.arc(center,e.value("value",0.0),color("#87dcee",153.0/255),2);}
        else if(kind=="fire-strike"){
            const double elapsed=age(e);
            const double opacity=vfx::fireStrikeHeight(elapsed,e.at("duration"));
            const auto& points=e.at("points");
            const Point from(points[0][0].get<double>(),points[0][1].get<double>());
            const Point to(points[1][0].get<double>(),points[1][1].get<double>());
            const Point front=glm::mix(from,to,std::clamp(elapsed/e.at("spread").get<double>(),0.0,1.0));
            if(opacity>0.0 && front!=from){
                const double width = vfx::fireTrailWidth * e.at("planeScale").get<double>() * 100;
                c.line(from,front,color("#fc6022",opacity*.7),width);
                c.line(from,front,color("#ffcf77",opacity),width*.44);
            }
        }
        else if(kind=="trail")c.line(p,{e.at("x2"),e.at("y2")},color(e.value("mat","")=="ice"?"#8bd8ee":"#d35734",e.value("mat","")=="ice"?176.0/255:170.0/255),16);
        else if(kind=="water-wave"){
            const double progress=std::clamp(age(e)/e.at("duration").get<double>(),0.0,1.0);
            const double front=vfx::waterWaveFront(progress),opacity=vfx::waterWaveOpacity(progress);
            c.arc(p,std::max(0.0,front*radius-1.5),color("#9beaff",opacity),3);
            c.arc(p,std::max(0.0,front-.25)*radius,color("#3ba6dc",opacity*.55),2);
        }
        else if(kind=="water-push"){
            const double duration=e.at("duration"),elapsed=std::min(age(e),duration);
            const Point attackVelocity(e.at("vx"),e.at("vy"));
            if(glm::length(attackVelocity)>.000001){
                const double progress=elapsed/duration;
                const auto crest=p+attackVelocity*vfx::waterPushTravel(elapsed,duration);
                const double width=e.at("stoneRadius").get<double>()*(.48+.70*progress);
                const double opacity=vfx::waterPushOpacity(progress);
                c.line(p,crest,color("#58d6f5",opacity*.55),width);
                c.arc(crest,width,color("#9beaff",opacity),2);
            }
        }
        else if(kind=="water-heal"){
            const double elapsed=age(e);
            const double opacity=vfx::waterHealOpacity(elapsed,e.at("duration"));
            for(const auto& line:vfx::waterHealLines){
                const double phaseOffset=vfx::waterHealPhase(line,elapsed);
                const double flow=phaseOffset/line.frequency;
                const double ringRadius=radius*line.radiusScale;
                const double width=line.width*3.0;
                c.arc(center,ringRadius,color("#55dff0",.65*opacity),width);
                for(int crest=0;crest<line.frequency;++crest){
                    const double angle=flow+crest*2.0*pi/line.frequency;
                    const double variation=vfx::waterHealSurfaceVariation(angle,elapsed,angle*line.frequency-phaseOffset);
                    c.arc(center,ringRadius,color("#eaffff",(.75+.20*variation)*opacity),width,angle,angle+.48+.16*variation);
                }
            }
        }
        else if(kind=="stone-shield"){
            const double progress=std::clamp(age(e)/vfx::stoneShieldSeconds,0.0,1.0);
            const double opacity=vfx::stoneShieldOpacity(progress);
            const double rim=radius*1.16;
            const double hit=std::atan2(e.at("dy").get<double>(),e.at("dx").get<double>());
            c.disk(center,rim,color("#65bcff",opacity*.18));
            c.arc(center,rim,color("#74deff",opacity),2.5);
            c.arc(center,rim,color("#defaff",opacity),3,hit-progress*pi,hit+progress*pi);
            if(e.at("spikes").get<bool>()){
                for(int i=0;i<vfx::stoneShieldSpokes;++i){
                    const double angle=hit+i*2*pi/vfx::stoneShieldSpokes;
                    const double length=radius*(.22+.30*(.5+.5*std::cos(angle-hit)));
                    c.triangle(center+polar(angle-.075,rim),center+polar(angle,rim+length),
                               center+polar(angle+.075,rim),color("#b7eeff",opacity));
                }
            }
        }
        else if(kind=="electric-relay"){
            if(const auto* target=find(e.at("otherId"))){
                const double elapsed=age(e);
                cord(c,center,point(*target),elapsed,e.at("id"),vfx::electricRelayReveal(e,elapsed),vfx::electricRelayOpacity(e,elapsed));
            }
        }
        else if(kind=="fire-pillar-rim"||kind=="fire-pillar"){
            const double opacity=kind=="fire-pillar-rim"?1.0:std::clamp(1.0-age(e)/e.at("duration").get<double>(),0.0,1.0);
            c.arc(p,radius,color("#ff601f",opacity),4);
        }
        else if(kind=="range"){const bool water=e.value("mat","")=="water";c.disk(center,e.value("value",0.0),color(water?"#2483ae":"#e67645",34.0/255*(1-t)));c.arc(center,e.value("value",0.0),color(water?"#18749c":"#c44d24",1-t),3);}
        else if(kind=="out"||kind=="break"){
            if(t>=1)continue;const bool out=kind=="out";const double normal=std::atan2(p.y-std::clamp(p.y,48.0,552.0),p.x-std::clamp(p.x,48.0,912.0)),travel=out&&!reduced?radius*(t*1.8+t*t):0;
            const auto departingCenter=p+polar(normal,travel)+Point(0,out&&!reduced?radius*t*t:0);c.stone(departingCenter,radius*(out&&!reduced?1-t*.85:1),e,1-ease(out||reduced?t:t/.22));
            if(!reduced){c.arc(out?Point(std::clamp(p.x,48.0,912.0),std::clamp(p.y,48.0,552.0)):p,radius*(out?1+t*1.5:.6+t*2),color(out?team(e):colors(e)[1],(out?.35:.4)*fade(t)),2*(1-t));fragments(c,e,t,out);}
        }else if(kind=="boss-burst"){
            for(int i=0;i<2;i++)c.arc(p,radius*(1+(reduced?0:ease(t)*(3+i))),color(team(e),fade(t)*.8),3*(1-t));
            if(!reduced)for(int i=0;i<24;i++){const double a=i*2*pi/24,d=radius*(1+ease(t)*4);c.line(p+polar(a,std::max(radius,d-radius*.45)),p+polar(a,d),color(colors(e)[1],fade(t)*.8),2);}
        }else if(kind=="spark")for(int k=0;k<4;k++){const double a=k*pi/2;c.line(p+polar(a,radius+3),p+polar(a+.2,radius+11+t*8),color("#f2cc4d",1-t),2);c.line(p+polar(a+.2,radius+11+t*8),p+polar(a,radius+19+t*8),color("#f2cc4d",1-t),2);}
        else c.arc(p,10+t*15,color("#fff",1-t),2);
    }
    for(const auto& u:units){
        const auto p=point(u);const double radius=u.at("r"),ring=radius+std::max(9.0,radius*.35);
        // shortcut: Concentric geometry approximates Canvas shadow blur until a shared Native blur pass exists.
        if(!u.value("nativeSurface",false))for(int i=7;i>=0;i--)c.disk(p+Point(0,8),radius+i,color("#192018",.025));
        if(!u.value("nativeSurface",false))c.stone(p,radius,u,1,!reduced);const double width=u.at("id")==state.at("actorId")?5:3;
        c.arc(p,ring,color("#edf4e5",102.0/255),width,-pi/2,pi*1.5);
        c.arc(p,ring,color(team(u),209.0/255),width,-pi/2,-pi/2+2*pi*std::clamp(u.at("hp").get<double>()/u.at("maxHP").get<double>(),0.0,1.0));
        if(!u.at("shock").is_null())c.arc(p,ring+9,color("#f2cc4d"),2,0,2*pi,2,4);
        if(!u.at("corrosion").is_null()){
            const bool full=u.at("corrosion").at("tier")==2;
            c.arc(p,ring+5,color("#233344",.92),full?5:4);
            c.arc(p,ring+5,vfx::glassCorrosionTint(full),full?3.5:2.5);
        }
    }
    appendClipped(c,magnetic);
    // Keep field-clipped aim geometry separate from outside bursts.
    Canvas aim;
    if(actor&&!cinematic&&(state["phase"]=="prepare"||state["phase"]=="aim"||state["phase"]=="ai")&&state.contains("nativeView")){
        const auto p=point(*actor);const auto& view=state.at("nativeView");const double radius=view.value("abilityRadius",0.0);
        if(radius)c.arc(p,radius,color(actor->value("mat","")=="water"?"#176d92":actor->value("mat","")=="ice"?"#87dcee":"#a54426"),1.5,0,2*pi,5,5);
        if(!view.at("aim").is_null()){
            const auto& range=view.at("aim");const double start=range.at("startRadius"),outer=range.at("maxRadius"),error=range.at("angleError"),angle=state.at("angle"),power=state.at("power"),a=angle*pi/180,e=error*pi/180;
            if(e>0){const int count=std::max(1,int(std::ceil(error)));for(int i=0;i<count;i++){const double aa=a-e+2*e*i/count,bb=a-e+2*e*(i+1)/count;aim.triangle(p+polar(aa,start),p+polar(aa,outer),p+polar(bb,outer),color(team(*actor),.2));aim.triangle(p+polar(aa,start),p+polar(bb,outer),p+polar(bb,start),color(team(*actor),.2));}}
            if(e>0){
                const auto border=color(team(*actor),.6);
                aim.arc(p,outer,border,1.2,a-e,a+e);aim.arc(p,start,border,1.2,a-e,a+e);
                aim.line(p+polar(a-e,start),p+polar(a-e,outer),border,1.2);
                aim.line(p+polar(a+e,start),p+polar(a+e,outer),border,1.2);
            }
            else if(range.at("powerError").get<double>()>0)aim.line(p+polar(a,range.at("minRadius")),p+polar(a,outer),color(team(*actor),.6),5);
            arrow(aim,p,angle,power,color(team(*actor)),start,error);
        }
    }
    if(!cinematic&&state.contains("shot")&&!state.at("shot").is_null()){
        const auto& shot=state.at("shot");double elapsed=state.value("clock",0.0)-shot.at("at").get<double>();for(const auto& sample:events)if(sample.payload&&sample.payload->value("kind","")=="launch"&&sample.payload->at("at")==shot.at("at"))elapsed=std::max(elapsed,sample.age);
        if(elapsed<.45){const auto& before=state.at("actorBefore");const double radius=before.is_object()?before.value("r",20.0):20;arrow(aim,point(shot),shot.at("angle"),shot.at("power"),color(before.is_object()?team(before):"#35577e"),radius+std::max(9.0,radius*.35)+6,0,true);}
    }
    appendClipped(c,aim);
    if(c.vertices.size()>2000000)throw std::runtime_error("NATIVE_2D_VERTEX_LIMIT");return std::move(c.vertices);
}
}
