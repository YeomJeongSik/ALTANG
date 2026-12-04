#pragma once

#include "../render/Effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace altang::vfx {

// Billboards and contact sparks
inline void appendBillboard(std::vector<EffectVertex>& vertices, glm::dvec3 origin, glm::dvec3 eye, double width, double height, glm::vec4 color) {
    const auto offset = eye - origin;
    const double length = std::hypot(offset.x, offset.z);
    const glm::dvec3 right = length > 1e-6 ? glm::dvec3(offset.z, 0, -offset.x) / length : glm::dvec3(1, 0, 0);
    const auto half = right * (width / 2);
    const glm::dvec3 up(0, height, 0);
    const std::array corners{origin - half, origin + half, origin + half + up, origin - half + up};
    constexpr std::array<glm::vec2,4> uv{{{0,0},{0,0},{0,1},{0,1}}};
    for (const int i : {0,1,2,0,2,3}) {
        const auto p = corners[i];
        vertices.push_back({{float(p.x),float(p.y),float(p.z)},{color.r,color.g,color.b,color.a},{uv[i].x,uv[i].y}});
    }
}

inline void appendContactBurst(std::vector<EffectVertex>& vertices, std::size_t& count, std::size_t limit, glm::dvec3 origin, glm::dvec3 eye, glm::dvec3 direction, double age) {
    if (age >= .15) {
        return;
    }
    const auto length = std::hypot(direction.x,direction.z);
    direction = length > 1e-6 ? direction/length : glm::dvec3(1,0,0);
    const glm::dvec3 across(-direction.z,0,direction.x);
    for (int i = 0; i < 7 && count < limit; ++i) {
        const double speed = 1.7 + .37*i;
        const auto p = origin + ((direction + across*((i-3)*.18))*speed + glm::dvec3(0,speed,0))*age;
        const auto color = altang::linearColor("#efc18e",float(.7*(1-age/.15)));
        appendBillboard(vertices,p,eye,.022,.035,color);
        ++count;
    }
}

// Fire pillar
inline void appendFirePillar(EffectGeometry& geometry, const SceneView& view, double x, double y, double radius, double age, double duration) {
    constexpr double riseSeconds = .18;
    const bool rising = age >= 0.0;
    const double fade = rising ? 1.0 - std::clamp((age - riseSeconds) / (duration - riseSeconds), 0.0, 1.0) : 1.0;
    const float opacity = float(fade * fade);
    effectRing(geometry.ground,x,y,radius,linearColor("#f8480b",opacity * .84f),0,.066,1.0,.014);
    effectRing(geometry.ground,x,y,radius,linearColor("#ffb24f",opacity * .88f),0,.023,1.0,.016);
    if (!rising || opacity <= 0.0f) {
        return;
    }

    constexpr int sectors = 48;
    constexpr int bands = 12;
    constexpr double turn = 2.0 * std::numbers::pi;
    constexpr double playbackRate = .65;
    const double animationAge = age * playbackRate;
    const double scale = radius * .01;
    const glm::dvec3 center((x - 480.0) * .01,.016,(y - 300.0) * .01);
    const double growth = std::clamp(age / riseSeconds,0.0,1.0);
    const double height = scale * 3.2 * growth * (2.0 - growth);

    const auto amber = linearColor("#ff9e35");
    const auto red = linearColor("#ed3812");
    const auto core = linearColor("#fff0af");
    const auto vertex = [&](double angle,double fraction) {
        const double swirl = angle + fraction * 3.9 - animationAge * 22.0;
        const double flow = .57 + .24 * std::sin(swirl * 5.0 - fraction * 13.0)
                               + .19 * std::sin(swirl * 9.0 + fraction * 23.0 - animationAge * 11.0);
        const double taper = std::cos(std::clamp((fraction - .68) / .32,0.0,1.0) * turn / 4.0);
        const double width = scale * taper * (.87 + .16 * flow * std::min(1.0,fraction * 9.0));
        const auto p = center + glm::dvec3(std::cos(angle) * width,
            height * fraction * (1.0 + (flow - .5) * .28 * fraction),std::sin(angle) * width);
        auto color = glm::mix(red,amber,float(flow * (1.0 - fraction * .45)));
        color = glm::mix(color,core,float(std::pow(1.0 - fraction,2.2) * flow));
        color.a = opacity * float((.13 + .20 * flow) * (1.0 - fraction * fraction));
        return EffectVertex{{float(p.x),float(p.y),float(p.z)},{color.r,color.g,color.b,color.a},{0,0}};
    };

    auto& fire = geometry.additive;
    for (int band = 0; band < bands; ++band) {
        const double bottom = double(band) / bands;
        const double top = double(band + 1) / bands;
        for (int sector = 0; sector < sectors; ++sector) {
            const double from = turn * sector / sectors;
            const double to = turn * (sector + 1) / sectors;
            const auto a = vertex(from,bottom), b = vertex(to,bottom);
            const auto c = vertex(to,top), d = vertex(from,top);
            for (const auto& point : {a,b,c,a,c,d}) {
                fire.push_back(point);
            }
        }
    }

    for (int i = 0; i < 32 && geometry.particleCount < view.particleLimit; ++i) {
        const double life = std::clamp((age - (i % 8) * .009) / (duration * .8),0.0,1.0);
        const double progress = life * playbackRate;
        const double angle = i * 2.3999632297 + progress * 2.3;
        const double spread = scale * (.56 + (i % 5) * .09 + progress * .30);
        const auto p = center + glm::dvec3(std::cos(angle) * spread,
            scale * progress * (2.0 + (i % 9) * .31),std::sin(angle) * spread);
        const auto color = linearColor(i % 3 == 0 ? "#ffe08d" : "#ff862b",opacity * float(std::sin(life * turn / 2.0)));
        appendBillboard(fire,p,glm::dvec3(view.eye),.019,.045,color);
        ++geometry.particleCount;
    }
}

// Fire trail and fire strike
inline constexpr double fireTrailWidth = .16;

inline double fireStrikeHeight(double age, double duration) {
    return std::clamp((duration - age) / .22,0.0,1.0);
}

inline void appendFireTrail(EffectGeometry& geometry, const SceneView& view, const Json& effect, double age, double lowering) {
    const double spread = effect.at("spread");
    if (age <= 0.0 || lowering <= 0.0) return;
    const double radius = effect.at("r").get<double>() * .01;
    const double planeScale = effect.value("planeScale",1.0);
    const double halfWidth = fireTrailWidth * planeScale / 2.0;
    const double height = radius * (4.75 * .75) * lowering;

    std::vector<glm::dvec3> points;
    for (const auto& p : effect.at("points")) {
        const glm::dvec3 point((p[0].get<double>() - 480.0) * .01,.012,(p[1].get<double>() - 300.0) * .01);
        if (points.empty() || glm::distance(points.back(),point) > .001) points.push_back(point);
    }
    if (points.size() < 2) return;

    struct Sample {glm::dvec3 point; double distance;};
    std::vector<Sample> path{{points.front(),0.0}};
    const auto appendSpan = [&](glm::dvec3 from,glm::dvec3 control,glm::dvec3 to) {
        const double length = glm::distance(from,control) + glm::distance(control,to);
        const int steps = std::clamp(int(std::ceil(length / (.09 * planeScale))),4,64);
        for (int step = 1; step <= steps; ++step) {
            const double t = double(step) / steps, u = 1.0 - t;
            const auto point = from*(u*u) + control*(2.0*u*t) + to*(t*t);
            path.push_back({point,path.back().distance + glm::distance(point,path.back().point)});
        }
    };
    if (points.size() == 2) {
        appendSpan(points.front(),(points.front() + points.back()) * .5,points.back());
    } else {
        for (std::size_t i = 1; i+1 < points.size(); ++i) {
            const auto from = i == 1 ? points.front() : (points[i-1] + points[i]) * .5;
            const auto to = i+2 == points.size() ? points.back() : (points[i] + points[i+1]) * .5;
            appendSpan(from,points[i],to);
        }
    }

    const double front = path.back().distance * std::min(1.0,age / spread);
    const double flickerAge = age * .23;
    constexpr double pi = std::numbers::pi;
    constexpr int archSlices = 4;
    const auto orange = linearColor("#ff5820");
    const auto gold = linearColor("#ffd780");
    const auto groundColor = linearColor("#77351c");
    const auto coverage = [&](double distance) {
        const double on = std::clamp((front - distance) / (.14 * planeScale),0.0,1.0);
        const double cap = std::clamp(std::min(distance,path.back().distance - distance) / (.16 * planeScale),0.0,1.0);
        return on * cap;
    };
    const auto vertex = [&](glm::dvec3 center, glm::dvec3 right, double distance, int slice) {
        const double arch = pi * slice / archSlices;
        const double visible = coverage(distance);
        const double flow = .65 + .24 * std::sin(distance * 18 / planeScale - flickerAge * 29 + slice)
                                + .11 * std::sin(distance * 43 / planeScale + flickerAge * 17);
        const auto p = center + right * (halfWidth * std::cos(arch))
                              + glm::dvec3(0,height * std::sin(arch) * flow * visible,0);
        auto color = glm::mix(gold,orange,float(std::sin(arch) * (.72 + .28 * flow)));
        color.a = float((.18 + .26 * flow) * visible * std::min(1.0,lowering * 3.0));
        return EffectVertex{{float(p.x),float(p.y),float(p.z)},{color.r,color.g,color.b,color.a},{0,0}};
    };
    const auto groundVertex = [&](glm::dvec3 p, double distance) {
        const float opacity = float(.38 * coverage(distance) * lowering);
        return EffectVertex{{float(p.x),.003f,float(p.z)},{groundColor.r,groundColor.g,groundColor.b,opacity},{0,0}};
    };

    auto& fire = geometry.additive;
    double emberDistance = .13 * planeScale;
    const auto rightAt = [&](std::size_t i, glm::dvec3 fallback) {
        const auto before = i > 0 ? path[i-1].point : path[i].point;
        const auto after = i+1 < path.size() ? path[i+1].point : path[i].point;
        const auto tangent = after - before;
        return glm::length(tangent) > .000001 ? glm::normalize(glm::dvec3(-tangent.z,0,tangent.x)) : fallback;
    };
    for (std::size_t i = 1; i < path.size() && path[i-1].distance < front; ++i) {
        const auto& a = path[i-1];
        const auto& b = path[i];
        const double length = b.distance - a.distance;
        if (length <= .000001) continue;
        const auto direction = (b.point - a.point) / length;
        const glm::dvec3 right(-direction.z,0,direction.x);
        const double end = std::min(b.distance,front);
        const auto tip = a.point + direction * (end - a.distance);
        const auto startRight = rightAt(i-1,right);
        const auto tipRight = glm::mix(startRight,rightAt(i,right),(end - a.distance) / length);
        const auto groundA = groundVertex(a.point + startRight * halfWidth,a.distance);
        const auto groundB = groundVertex(a.point - startRight * halfWidth,a.distance);
        const auto groundC = groundVertex(tip - tipRight * halfWidth,end);
        const auto groundD = groundVertex(tip + tipRight * halfWidth,end);
        for (const auto& v : {groundA,groundB,groundC,groundA,groundC,groundD}) {
            geometry.ground.push_back(v);
        }
        for (int slice = 0; slice < archSlices; ++slice) {
            const auto p = vertex(a.point,startRight,a.distance,slice);
            const auto q = vertex(a.point,startRight,a.distance,slice+1);
            const auto r = vertex(tip,tipRight,end,slice+1);
            const auto s = vertex(tip,tipRight,end,slice);
            for (const auto& v : {p,q,r,p,r,s}) fire.push_back(v);
        }
        for (; emberDistance < end && geometry.particleCount < view.particleLimit; emberDistance += .15 * planeScale) {
            const double phase = age * 1.35 + emberDistance * 8.3 / planeScale;
            const double lift = phase - std::floor(phase);
            const double intensity = std::min(1.0,(front - emberDistance) * 12.0 / planeScale) * lowering * std::sin(pi * lift);
            const auto p = a.point + direction * (emberDistance - a.distance)
                + right * (std::sin(phase * 4.5) * halfWidth * .6) + glm::dvec3(0,height * lift * .75,0);
            appendBillboard(fire,p,glm::dvec3(view.eye),.023 * planeScale,.043 * lowering,linearColor("#ffbf6f",float(intensity)));
            ++geometry.particleCount;
        }
    }
}

// Water wave
inline constexpr double waterWaveInitialFront = .16;
inline constexpr double waterWaveTravel = 1.06;
inline constexpr double waterWaveFullRadiusAt = (1.0 - waterWaveInitialFront) / waterWaveTravel;

inline double waterWaveFront(double progress) {
    return std::min(1.0,waterWaveInitialFront + waterWaveTravel * progress);
}

inline double waterWaveOpacity(double progress) {
    return std::min(1.0,progress * 15.0) * std::clamp((1.0 - progress) / (1.0 - waterWaveFullRadiusAt),0.0,1.0);
}

inline double waterEffectHeight(double stoneRadius) {
    return stoneRadius * .10;
}

inline float waterFoamStrength(double crest,double pattern) {
    return float(std::min(1.0,2.0 * crest * crest * pattern));
}

inline void appendWaterWave(EffectGeometry& geometry,const SceneView& view,const Json& effect,double age) {
    const double progress = std::clamp(age / effect.at("duration").get<double>(),0.0,1.0);
    const double opacity = waterWaveOpacity(progress);
    if (opacity <= 0.0) return;

    const double radius = effect.at("r").get<double>() * .01;
    const double baseScale = effect.at("stoneRadius").get<double>() * .025;
    const double motionProgress = std::min(progress,waterWaveFullRadiusAt);
    const double heightScale = waterEffectHeight(effect.at("stoneRadius")) * std::min(1.0,motionProgress * 15.0);
    const glm::dvec3 center((effect.at("x").get<double>() - 480.0) * .01,.016,(effect.at("y").get<double>() - 300.0) * .01);
    const double front = waterWaveFront(progress);
    const double inner = std::max(0.0,front - .46);
    constexpr double turn = 2.0 * std::numbers::pi;
    constexpr int sectors = 64;
    constexpr int bands = 14;
    const auto blue = linearColor("#0875aa");
    const auto cyan = linearColor("#58d6f5");
    const auto foam = linearColor("#eefeff");
    const auto vertex = [&](double angle,double distance) {
        const double behind = front - distance;
        const double crest = std::max(0.0,1.0 - std::abs(behind - .07) / .09);
        const double ripple = std::max(0.0,1.0 - std::abs(behind - .27) / .13);
        const double foamPattern = .65 + .23 * std::sin(angle * 11 + motionProgress * 6)
                                       + .12 * std::sin(angle * 23 - motionProgress * 5);
        const double height = heightScale * (crest * (.15 + .04 * foamPattern) + ripple * .06);
        const auto p = center + glm::dvec3(std::cos(angle) * distance * radius,height,std::sin(angle) * distance * radius);
        auto color = glm::mix(blue,cyan,float(crest * .8 + ripple * .35));
        color = glm::mix(color,foam,waterFoamStrength(crest,foamPattern));
        color.a = float(opacity * (crest * .85 + ripple * .42));
        return EffectVertex{{float(p.x),float(p.y),float(p.z)},{color.r,color.g,color.b,color.a},{0,0}};
    };

    for (int band = 0; band < bands; ++band) {
        const double inside = inner + (front - inner) * band / bands;
        const double outside = inner + (front - inner) * (band + 1) / bands;
        for (int sector = 0; sector < sectors; ++sector) {
            const double from = turn * sector / sectors, to = turn * (sector + 1) / sectors;
            const auto a = vertex(from,inside), b = vertex(to,inside);
            const auto c = vertex(to,outside), d = vertex(from,outside);
            for (const auto& v : {a,b,c,a,c,d}) geometry.particles.push_back(v);
        }
    }

    for (int i = 0; i < 18 && geometry.particleCount < view.particleLimit; ++i) {
        const double angle = i * 2.3999632297;
        const double distance = radius * std::max(0.0,front - .08 - .015 * (i % 5));
        const double lift = .1 + .15 * std::max(0.0,std::sin(motionProgress * 8 + i));
        const auto p = center + glm::dvec3(std::cos(angle) * distance,heightScale * lift,std::sin(angle) * distance);
        appendBillboard(geometry.particles,p,glm::dvec3(view.eye),baseScale * .033,baseScale * .042,
                        linearColor("#ddf9ff",float(opacity * .78)));
        ++geometry.particleCount;
    }
}

// Enhanced water push
inline double waterPushTravel(double age,double duration) {
    return age * (1.0 - .35 * std::clamp(age / duration,0.0,1.0));
}

inline double waterPushOpacity(double progress) {
    const double remaining = 1.0 - std::clamp(progress,0.0,1.0);
    return remaining * remaining;
}

inline void appendWaterPush(EffectGeometry& geometry,const Json& effect,double age) {
    const double duration = effect.at("duration");
    const double radius = effect.at("stoneRadius").get<double>() * .01;
    const glm::dvec3 attackVelocity(effect.at("vx").get<double>() * .01,0,effect.at("vy").get<double>() * .01);
    if (age < 0.0 || age >= duration || glm::length(attackVelocity) <= .000001) return;

    const glm::dvec3 origin((effect.at("x").get<double>() - 480.0) * .01,.018,(effect.at("y").get<double>() - 300.0) * .01);
    const auto direction = glm::normalize(attackVelocity);
    const glm::dvec3 right(-direction.z,0,direction.x);
    const double lift = waterEffectHeight(effect.at("stoneRadius")) * .19;
    const auto blue = linearColor("#0875aa");
    const auto cyan = linearColor("#58d6f5");
    const auto foam = linearColor("#eefeff");
    constexpr int sectors = 48, sides = 8, lengthSegments = 18;
    constexpr double turn = 2.0 * std::numbers::pi;
    const double opacity = waterPushOpacity(age / duration);
    const auto leadingOffset = attackVelocity * waterPushTravel(age,duration);
    auto& waterGeometry = geometry.particles;
    const auto ribbonVertex = [&](double along,double across) {
        const double ripple = .65 + .23 * std::sin(along * 11 - age * 9 + across * 2)
                                   + .12 * std::sin(along * 23 + age * 7);
        const double arch = 1.0 - across * across;
        const double crest = arch * (.40 + .60 * ripple);
        const double width = radius * (.40 + .28 * along);
        const auto p = origin + leadingOffset * along + right * (across * width)
            + glm::dvec3(0,lift * crest * (.23 + .31 * along),0);
        const auto water = glm::mix(blue,cyan,float(crest));
        const auto color = glm::mix(water,foam,waterFoamStrength(crest,ripple));
        return EffectVertex{{float(p.x),float(p.y),float(p.z)},
                            {color.r,color.g,color.b,float(opacity * (.15 + .48 * arch))},{0,0}};
    };
    if (age > 0.0) {
        for (int segment = 0; segment < lengthSegments; ++segment) {
            const double from = double(segment) / lengthSegments, to = double(segment + 1) / lengthSegments;
            for (int side = 0; side < sides; ++side) {
                const double left = -1.0 + 2.0 * side / sides, rightEdge = -1.0 + 2.0 * (side + 1) / sides;
                const auto a = ribbonVertex(from,left), b = ribbonVertex(to,left);
                const auto c = ribbonVertex(to,rightEdge), d = ribbonVertex(from,rightEdge);
                for (const auto& v : {a,b,c,a,c,d}) waterGeometry.push_back(v);
            }
        }
    }

    for (int ring = 0; ring < 2; ++ring) {
        const double localAge = age - ring * .055;
        if (localAge < 0.0) continue;
        const double progress = localAge / (duration - ring * .055);
        const double ringOpacity = opacity * (ring == 0 ? 1.0 : .64);
        const auto center = origin + attackVelocity * waterPushTravel(localAge,duration);
        const double spread = (.48 + progress * .70) * (ring == 0 ? 1.0 : .76);
        const auto vertex = [&](double angle,double section) {
            const double ripple = .65 + .23 * std::sin(angle * 11 - localAge * 9)
                                       + .12 * std::sin(angle * 23 + localAge * 7);
            const double crest = .5 + .5 * std::cos(section);
            const double width = radius * spread * (.65 + .20 * ripple + .12 * std::cos(section));
            const double height = lift * spread * (.14 + .86 * (.5 + .5 * std::sin(angle))) * (.78 + .22 * crest);
            const auto p = center + right * (std::cos(angle) * width)
                + glm::dvec3(0,height,0) + direction * (radius * .17 * std::sin(section));
            const auto water = glm::mix(blue,cyan,float(crest));
            const auto color = glm::mix(water,foam,waterFoamStrength(crest,ripple));
            return EffectVertex{{float(p.x),float(p.y),float(p.z)},
                                {color.r,color.g,color.b,float(ringOpacity * (.42 + .48 * crest))},{0,0}};
        };
        for (int sector = 0; sector < sectors; ++sector) {
            const double from = turn * sector / sectors, to = turn * (sector + 1) / sectors;
            for (int side = 0; side < sides; ++side) {
                const double inner = turn * side / sides, outer = turn * (side + 1) / sides;
                const auto a = vertex(from,inner), b = vertex(to,inner);
                const auto c = vertex(to,outer), d = vertex(from,outer);
                for (const auto& v : {a,b,c,a,c,d}) waterGeometry.push_back(v);
            }
        }
    }
}

// Water healing
inline constexpr double waterHealRadiusScale = 1.75;

struct WaterHealLine {
    double amplitude;
    int frequency;
    double speed;
    double width;
    double phaseDegrees;
    double radiusScale;
};

inline constexpr std::array waterHealLines{
    WaterHealLine{.32,2,3.6,1.00,0.0,waterHealRadiusScale},
    WaterHealLine{.20,3,5.4,.38,135.0,waterHealRadiusScale * (2.04 / 2.15)},
};

inline double waterHealPhase(const WaterHealLine& line,double age) {
    return line.speed * age - line.phaseDegrees * std::numbers::pi / 180.0;
}

inline double waterHealOpacity(double age,double duration) {
    constexpr double fadeSeconds = .18;
    const double t = std::clamp(std::min(age,duration - age) / fadeSeconds,0.0,1.0);
    return t * t * (3.0 - 2.0 * t);
}

inline double waterHealSurfaceVariation(double angle,double age,double phase) {
    const double swell = std::sin(3.0 * angle - 2.4 * age + .45 * std::sin(phase));
    const double ripples = std::sin(7.0 * angle - 6.5 * age + .7 * swell);
    return .65 * swell + .35 * ripples;
}

inline void appendWaterHeal(EffectGeometry& geometry,double x,double y,double radius,double age,double duration) {
    const double opacity = waterHealOpacity(age,duration);
    if (opacity <= 0.0) return;
    const glm::dvec3 center((x - 480.0) * .01,.012,(y - 300.0) * .01);
    const double size = radius * .01;
    constexpr double turn = 2.0 * std::numbers::pi;
    constexpr int sectors = 56, sides = 8;
    const auto blue = linearColor("#0a879f");
    const auto cyan = linearColor("#5ee9ef");
    const auto foam = linearColor("#eaffff");
    for (std::size_t ring = 0; ring < waterHealLines.size(); ++ring) {
        const auto& line = waterHealLines[ring];
        const double phaseOffset = waterHealPhase(line,age);
        const auto vertex = [&](double angle,double section) {
            const double phase = angle * line.frequency - phaseOffset;
            const double wave = std::sin(phase);
            const double variation = waterHealSurfaceVariation(angle,age,phase);
            const double crest = .5 + .5 * std::sin(section);
            const double tube = .105 * size * line.width * (1.0 + .18 * variation);
            const double foamPattern = std::clamp(.52 + .30 * variation
                + .22 * std::sin(11.0 * angle - 12.0 * age + section + variation),0.0,1.0);
            const double distance = size * line.radiusScale + tube * std::cos(section);
            const double height = std::max(0.0,size * (.62 + .15 * double(ring) + line.amplitude * wave) + tube * std::sin(section));
            const auto p = center + glm::dvec3(std::cos(angle) * distance,height,std::sin(angle) * distance);
            const auto color = glm::mix(glm::mix(blue,cyan,float(crest)),foam,waterFoamStrength(crest,foamPattern));
            return EffectVertex{{float(p.x),float(p.y),float(p.z)},
                                {color.r,color.g,color.b,float(opacity * (.42 + .5 * crest))},{0,0}};
        };
        for (int sector = 0; sector < sectors; ++sector) {
            const double from = turn * sector / sectors, to = turn * (sector + 1) / sectors;
            for (int side = 0; side < sides; ++side) {
                const double inner = turn * side / sides, outer = turn * (side + 1) / sides;
                const auto a = vertex(from,inner),b = vertex(to,inner);
                const auto c = vertex(to,outer),d = vertex(from,outer);
                for (const auto& v : {a,b,c,a,c,d}) geometry.particles.push_back(v);
            }
        }
    }
}

// Glass corrosion
inline glm::vec4 glassCorrosionTint(bool full) {
    return linearColor(full ? "#e296ff" : "#4ae9e5");
}

inline void appendGlassCorrosion(std::vector<EffectVertex>& vertices,const ModelAsset& shell,const Json& stone,bool reduced) {
    const auto& corrosion = stone.at("corrosion");
    if (corrosion.is_null()) return;
    const bool full = corrosion.at("tier") == 2;
    const float progress = full ? .75f : .55f;
    const auto model = stoneModel(stone,reduced);
    const auto tint = glassCorrosionTint(full);

    for (const auto index : shell.indices) {
        const auto& vertex = shell.vertices[index];
        const auto& p = vertex.position;
        const auto position = model * glm::vec4(p[0] * 1.09f,p[1] * 1.17f + .025f,p[2] * 1.09f,1.0f);
        vertices.push_back({{position.x,position.y,position.z},{tint.r,tint.g,tint.b,progress},
                            {vertex.uv[0] - 2.0f,vertex.uv[1]}});
    }
}

// Electric shock, relay, and magnetic links
inline double electricNoise(double seed) {
    const double value = std::sin(seed * 12.9898) * 43758.5453;
    return 2.0 * (value - std::floor(value)) - 1.0;
}

inline void electricRibbon(std::vector<EffectVertex>& out,glm::dvec3 a,glm::dvec3 b,glm::dvec3 eye,double width,float opacity) {
    const auto normal = glm::cross(b-a,eye-(a+b)*.5);
    const double size = glm::length(normal);
    if (size <= .000001 || opacity <= 0) return;
    const auto strip = [&](double halfWidth,glm::vec4 color) {
        const auto offset = normal * (halfWidth / size);
        effectTriangle(out,a-offset,b-offset,b+offset,color);
        effectTriangle(out,a-offset,b+offset,a+offset,color);
    };
    strip(width * 1.35,linearColor("#7865ff",opacity * .48f));
    strip(width * .52,linearColor("#d4eaff",opacity));
}

template<class Emit>
inline void electricCord(glm::dvec3 from,glm::dvec3 to,double age,double seed,double reveal,Emit emit) {
    const auto delta = to - from;
    const double length = glm::length(delta);
    if (length <= .000001 || reveal <= 0.0) return;
    const glm::dvec3 up(0,1,0);
    const glm::dvec3 sideways(-delta.z,0,delta.x);
    const auto across = sideways / length;
    const double jitter = std::min(.075,length*.16);
    const double epoch = std::floor(age*24.0);
    constexpr int segments = 16;
    auto previous = from;
    for (int i = 1; i <= segments; ++i) {
        const double t = double(i)/segments;
        const double segmentSeed = seed + i*8.31 + epoch*16.07;
        const double taper = std::sin(std::numbers::pi*t);
        const auto point = glm::mix(from,to,t) + jitter*taper *
            (across*electricNoise(segmentSeed) + up*electricNoise(segmentSeed+4.79)*.7);
        const double fraction = std::clamp(reveal*segments - (i-1),0.0,1.0);
        emit(previous,glm::mix(previous,point,fraction));
        if (fraction < 1.0) break;
        previous = point;
    }
}

inline double electricRelayReveal(const Json& effect,double age) {
    return std::clamp(age/effect.at("travel").get<double>(),0.0,1.0);
}

inline float electricRelayOpacity(const Json& effect,double age) {
    const double travel = effect.at("travel"), duration = effect.at("duration");
    return float(std::clamp((duration-age)/(duration-travel),0.0,1.0));
}

inline void appendDirectElectric(std::vector<EffectVertex>& out,const Json& stone,glm::dvec3 eye,double age) {
    const double radius = stone.at("r").get<double>()*.01;
    const glm::dvec3 center = gameWorld(stone.at("x"),stone.at("y"));
    const double seed = stone.at("id").get<double>() * 4.37;
    const double epoch = std::floor(age*16.0);
    for (int arc = 0; arc < 5; ++arc) {
        const double rotation = arc*1.25663706 + age*1.8 + seed;
        const double pulse = .74 + .22*std::sin(age*19.0 + arc*5.7 + seed);
        const auto point = [&](int i) {
            const double progress = double(i)/11.0;
            const double variation = electricNoise(epoch*17.1 + arc*37.2 + i*8.03 + seed);
            const double angle = rotation + progress*(1.42 + .14*arc);
            const double spread = radius*(.80 + .25*std::sin(progress*std::numbers::pi) + .10*variation);
            return center + glm::dvec3(std::cos(angle)*spread,
                radius*(.28 + .44*std::sin(progress*std::numbers::pi) + .20*variation),
                std::sin(angle)*spread);
        };
        auto previous = point(0);
        for (int i = 1; i <= 11; ++i) {
            const auto next = point(i);
            electricRibbon(out,previous,next,eye,.012,float(pulse));
            if (i == 4 || i == 8) {
                const auto end = next + (next-center)*.22 + glm::dvec3(0,radius*.18,0);
                electricRibbon(out,next,end,eye,.007,float(pulse*.76));
            }
            previous = next;
        }
    }
}

// Stone resistance and reflection
inline constexpr double stoneShieldSeconds = .68;
inline constexpr int stoneShieldSpokes = 12;

inline double stoneShieldOpacity(double progress) {
    return std::min(1.0, .28 + 14.0 * progress) * std::pow(std::max(0.0, 1.0 - progress), 1.4);
}

inline void appendStoneShield(EffectGeometry& geometry, const Json& stone, const Json& effect, double age) {
    const double progress = std::clamp(age / stoneShieldSeconds, 0.0, 1.0);
    const double opacity = stoneShieldOpacity(progress);
    if (opacity <= 0.0) return;

    const bool reflected = effect.at("spikes").get<bool>();
    const double radius = effect.at("r").get<double>() * .01;
    const glm::dvec3 center((stone.at("x").get<double>() - 480) * .01, .055,
                            (stone.at("y").get<double>() - 300) * .01);
    const double hitAngle = std::atan2(effect.at("dy").get<double>(), effect.at("dx").get<double>());
    constexpr double turn = 2.0 * std::numbers::pi;
    const auto point = [&](double angle, double elevation) {
        const double reach = radius * 1.16 * std::cos(elevation);
        return center + glm::dvec3(reach * std::cos(angle), radius * .84 * std::sin(elevation),
                                  reach * std::sin(angle));
    };

    constexpr int sectors = 48;
    constexpr int bands = 10;
    constexpr double elevationStep = std::numbers::pi / (2 * bands);
    for (int band = 0; band < bands; ++band) {
        const double low = band * elevationStep;
        const double high = low + elevationStep;
        for (int sector = 0; sector < sectors; ++sector) {
            const double start = turn * sector / sectors;
            const double end = start + turn / sectors;
            const double mid = (start + end) * .5;
            const double alignment = std::cos(mid - hitAngle) * std::cos((low + high) * .5);
            const double distance = std::acos(std::clamp(alignment, -1.0, 1.0));
            const double wave = std::exp(-std::pow((distance - progress * 3.7) * 6.0, 2.0));
            const double flash = std::exp(-distance * 3.5 - progress * 10.0);
            const auto tint = linearColor("#63d8ff", float(opacity * (.10 + .45 * wave + .32 * flash)));
            const auto a = point(start, low), b = point(end, low);
            const auto c = point(end, high), d = point(start, high);
            effectTriangle(geometry.particles, a, b, c, tint);
            effectTriangle(geometry.particles, a, c, d, tint);
        }
    }
    effectRing(geometry.additive, stone.at("x"), stone.at("y"), radius * 116.0,
               linearColor("#85e5ff", float(.55 * opacity)), 0, .02, 1, center.y);
    if (!reflected) return;

    for (const double elevation : {.24, .70, 1.11}) {
        for (int i = 0; i < stoneShieldSpokes; ++i) {
            const double angle = hitAngle + i * turn / stoneShieldSpokes + elevation;
            const auto base = point(angle, elevation);
            const glm::dvec3 outward(std::cos(angle) * std::cos(elevation), std::sin(elevation),
                                     std::sin(angle) * std::cos(elevation));
            const double accent = .5 + .5 * std::cos(angle - hitAngle);
            const double length = radius * (.22 + .30 * accent) * std::min(1.0, .60 + 6.0 * progress);
            const auto tip = base + outward * length;
            const auto a = point(angle - .075, elevation);
            const auto b = point(angle + .075, elevation);
            const auto c = point(angle, elevation + .125);
            const auto d = point(angle, elevation - .125);
            const auto light = linearColor("#d2fbff", float(opacity * .95));
            const auto dark = linearColor("#249bdb", float(opacity * .85));
            effectTriangle(geometry.particles, a, c, tip, light);
            effectTriangle(geometry.particles, c, b, tip, dark);
            effectTriangle(geometry.particles, b, d, tip, light);
            effectTriangle(geometry.particles, d, a, tip, dark);
        }
    }
}

}
