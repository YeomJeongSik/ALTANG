#pragma once
#include <array>
#include <optional>

namespace altang {
enum class InputKey{Fire,Cancel,Pause,ToggleView,Left,Right,Save,SaveAs,Open,Undo,Redo,FocusRuntime,Count};
enum class InputIntent{Fire,Cancel,Pause,ToggleView,AimLeft,AimRight,Save,SaveAs,Open,Undo,Redo,FocusRuntime};
struct InputCapture{bool modal{},text{},ime{},gesture{},editor{},runtimeFocused{true};};
class InputRouter {
public:
    std::optional<InputIntent> key(InputKey key,bool down,bool repeat,const InputCapture& capture);
    void focus(bool active);
    bool held(InputKey key)const{return held_[static_cast<unsigned>(key)];}
    bool relative()const{return relative_;}
    void relative(bool value){relative_=focused_&&value;}
    static double relativeAngle(double degrees,double deltaX,double viewportWidth);
    static std::optional<std::array<double,2>> logicalPoint(double x,double y,double width,double height);
private:std::array<bool,static_cast<unsigned>(InputKey::Count)> held_{},admitted_{};bool focused_{true},relative_{};
};
}
