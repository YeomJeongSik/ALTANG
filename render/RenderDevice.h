#pragma once

namespace altang {

class RenderDevice {
public:
    RenderDevice();
    void clear(int width, int height);
    void verifyClear(int width, int height) const;
};

}
