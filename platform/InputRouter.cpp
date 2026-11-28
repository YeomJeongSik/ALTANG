#include "InputRouter.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace altang {
std::optional<InputIntent> InputRouter::key(InputKey key,bool down,bool repeat,const InputCapture& capture){
    auto& pressed=held_.at(static_cast<unsigned>(key));auto& admitted=admitted_.at(static_cast<unsigned>(key));const bool edge=down&&!pressed&&!repeat;pressed=down;
    if(!down||!focused_||capture.modal||capture.text||capture.ime){admitted=false;return {};}
    const bool arrow=key==InputKey::Left||key==InputKey::Right;
    if(!edge&&!(repeat&&arrow&&admitted))return {};
    if(key==InputKey::FocusRuntime)return InputIntent::FocusRuntime;
    if(key==InputKey::Save)return InputIntent::Save;
    if(key==InputKey::SaveAs)return InputIntent::SaveAs;
    if(key==InputKey::Open)return InputIntent::Open;
    if(key==InputKey::Cancel&&!capture.gesture){relative_=false;return InputIntent::Cancel;}
    if(capture.editor){admitted=false;if(key==InputKey::Undo)return InputIntent::Undo;if(key==InputKey::Redo)return InputIntent::Redo;return {};}
    if(capture.gesture||!capture.runtimeFocused){admitted=false;return {};}
    admitted=true;
    switch(key){case InputKey::Fire:return InputIntent::Fire;case InputKey::Cancel:relative_=false;return InputIntent::Cancel;case InputKey::Pause:return InputIntent::Pause;case InputKey::ToggleView:relative_=false;return InputIntent::ToggleView;case InputKey::Left:return InputIntent::AimLeft;case InputKey::Right:return InputIntent::AimRight;default:return {};}
}
void InputRouter::focus(bool active){focused_=active;if(!active){held_.fill(false);admitted_.fill(false);relative_=false;}}
double InputRouter::relativeAngle(double degrees,double deltaX,double width){if(!std::isfinite(degrees)||!std::isfinite(deltaX)||!std::isfinite(width)||width<=0)throw std::runtime_error("RELATIVE_AIM_INVALID");double value=std::fmod(degrees+deltaX/width*360,360);return value<0?value+360:value;}
std::optional<std::array<double,2>> InputRouter::logicalPoint(double x,double y,double width,double height){
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return {};
    const double scale=std::min(width/960,height/600),left=(width-960*scale)/2,top=(height-600*scale)/2;
    const double lx=(x-left)/scale,ly=(y-top)/scale;if(lx<0||ly<0||lx>960||ly>600)return {};return std::array{lx,ly};
}
}
