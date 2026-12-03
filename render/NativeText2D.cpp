#include "NativeText2D.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace altang {
namespace {
void require(HRESULT result){if(FAILED(result))throw std::runtime_error("NATIVE_TEXT_RASTER");}
std::vector<UINT32> codepoints(const std::string& text){
    if(text.size()>4096)throw std::runtime_error("NATIVE_TEXT_SIZE");
    if(text.empty())return {};
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(!count)throw std::runtime_error("NATIVE_TEXT_UTF8");
    std::wstring utf16(count,L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),utf16.data(),count)!=count)throw std::runtime_error("NATIVE_TEXT_UTF8");
    std::vector<UINT32> result;result.reserve(count);
    for(int i=0;i<count;i++){
        UINT32 value=utf16[i];
        if(value>=0xd800&&value<=0xdbff){value=0x10000+((value-0xd800)<<10)+(utf16[++i]-0xdc00);}
        result.push_back(value);
    }
    return result;
}
double number(const Json& row,const char* key,double low,double high){
    const double result=row.at(key).get<double>();
    if(!std::isfinite(result)||result<low||result>high)throw std::runtime_error("NATIVE_TEXT_RANGE");
    return result;
}
}
NativeText2D::NativeText2D(const std::filesystem::path& font){
    require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(factory_.GetAddressOf())));
    Microsoft::WRL::ComPtr<IDWriteFontFile> file;require(factory_->CreateFontFileReference(font.c_str(),nullptr,&file));
    BOOL supported{};DWRITE_FONT_FILE_TYPE type;DWRITE_FONT_FACE_TYPE face;UINT32 count{};
    require(file->Analyze(&supported,&type,&face,&count));if(!supported||count!=1)throw std::runtime_error("NATIVE_TEXT_FONT");
    auto* source=file.Get();
    require(factory_->CreateFontFace(face,1,&source,0,DWRITE_FONT_SIMULATIONS_NONE,&regular_));
    require(factory_->CreateFontFace(face,1,&source,0,DWRITE_FONT_SIMULATIONS_BOLD,&bold_));
}
NativeText2D::Frame NativeText2D::prepare(const Json& labels,std::string_view currentAtlas,double rasterScale){
    if(!std::isfinite(rasterScale)||rasterScale<1||rasterScale>4)throw std::runtime_error("NATIVE_TEXT_SCALE");
    if(!labels.is_array()||labels.size()>1365)throw std::runtime_error("NATIVE_TEXT_LABEL_LIMIT");
    std::vector<std::string> keys;keys.reserve(labels.size());bool missing=!height_;
    for(const auto& row:labels){
        number(row,"x",-100000,100000);number(row,"y",-100000,100000);number(row,"size",1,64);number(row,"alpha",0,1);
        linearColor(row.at("color").get<std::string>());
        const auto text=row.at("text").get<std::string>();(void)row.at("bold").get<bool>();
        if(text.size()>4096)throw std::runtime_error("NATIVE_TEXT_SIZE");
        keys.push_back(canonical(Json::array({text,row.at("size"),row.at("bold"),rasterScale})));missing|=!slots_.contains(keys.back());
    }
    if(missing){
        // Retain packed strings until the fixed atlas fills; publish only a complete candidate.
        auto pack=[&](bool reset){
            std::map<std::string,Slot> slots;std::string pixels;
            struct Raster {int x,y,width,height;std::vector<BYTE> alpha;};std::vector<Raster> rasters;
            int height=reset?0:height_,x=reset?1:x_,y=reset?1:y_,rowHeight=reset?0:rowHeight_;
            Json added=Json::array();int minX=1024,minY=4096,maxX=0,maxY=0;
            auto grow=[&](int wanted){
                int next=std::max(1024,height);while(next<wanted)next*=2;
                if(next>4096)return false;
                if(next!=height){std::string candidate(std::size_t(next)*4096,'\0');const auto& source=pixels.empty()?pixels_:pixels;if(height)std::memcpy(candidate.data()+std::size_t(next-height)*4096,source.data(),std::size_t(height)*4096);pixels.swap(candidate);height=next;std::memset(pixels.data()+std::size_t(height-1)*4096,255,4);}
                return true;
            };
            if(!grow(1))return false;
            for(std::size_t index=0;index<labels.size();index++){
                const auto& key=keys[index];if(slots.contains(key)||(!reset&&slots_.contains(key)))continue;
                const auto& row=labels[index];const auto text=row.at("text").get<std::string>();const auto unicode=codepoints(text);
                if(unicode.empty()){slots.emplace(key,Slot{});added.push_back(key);continue;}
                auto* face=row.at("bold").get<bool>()?bold_.Get():regular_.Get();
                const float size=static_cast<float>(number(row,"size",1,64)*rasterScale);
                std::vector<UINT16> glyphs(unicode.size());std::vector<DWRITE_GLYPH_METRICS> metrics(unicode.size());std::vector<FLOAT> advances(unicode.size());
                require(face->GetGlyphIndices(unicode.data(),static_cast<UINT32>(unicode.size()),glyphs.data()));
                require(face->GetDesignGlyphMetrics(glyphs.data(),static_cast<UINT32>(glyphs.size()),metrics.data(),FALSE));
                DWRITE_FONT_METRICS fontMetrics;face->GetMetrics(&fontMetrics);double total=0;
                for(std::size_t i=0;i<glyphs.size();i++){advances[i]=size*metrics[i].advanceWidth/fontMetrics.designUnitsPerEm;total+=advances[i];}
                DWRITE_GLYPH_RUN run{face,size,static_cast<UINT32>(glyphs.size()),glyphs.data(),advances.data(),nullptr,FALSE,0};
                Microsoft::WRL::ComPtr<IDWriteGlyphRunAnalysis> analysis;
                require(factory_->CreateGlyphRunAnalysis(&run,1,nullptr,DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,DWRITE_MEASURING_MODE_NATURAL,0,0,&analysis));
                RECT bounds;require(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1,&bounds));
                const int width=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
                if(width<0||width>1022||h<0||h>4094)throw std::runtime_error("NATIVE_TEXT_ATLAS_SIZE");
                if(x+width+1>1024){x=1;y+=rowHeight+2;rowHeight=0;}
                if(!grow(y+h+1))return false;
                slots.emplace(key,Slot{x,y,width,h,(bounds.left-total/2)/rasterScale,bounds.top/rasterScale,total/rasterScale});added.push_back(key);
                if(width&&h){
                    minX=std::min(minX,x);maxX=std::max(maxX,x+width);minY=std::min(minY,y);maxY=std::max(maxY,y+h);
                    std::vector<BYTE> alpha(std::size_t(width)*h*3);
                    require(analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1,&bounds,alpha.data(),static_cast<UINT32>(alpha.size())));
                    rasters.push_back({x,y,width,h,std::move(alpha)});
                }
                x+=width+2;rowHeight=std::max(rowHeight,h);
            }
            auto key=contentHash("native-text2d","directwrite-packed-1",Json::array({reset?std::string{}:key_,added,height}));
            AtlasPatch update;if(!reset&&height==height_&&maxX>minX&&maxY>minY){update.baseKey=key_;update.region={minX,height-maxY,maxX-minX,maxY-minY};}
            // Rasterize first; publish only after every glyph and allocation succeeds.
            auto& destination=pixels.empty()?pixels_:pixels;
            for(const auto& raster:rasters)for(int py=0;py<raster.height;py++)for(int px=0;px<raster.width;px++){
                const auto source=(std::size_t(py)*raster.width+px)*3,target=(std::size_t(height-1-raster.y-py)*1024+raster.x+px)*4;
                std::memset(destination.data()+target,255,3);destination[target+3]=char((int(raster.alpha[source])+raster.alpha[source+1]+raster.alpha[source+2]+1)/3);
            }
            if(!pixels.empty())pixels_.swap(pixels);if(reset)slots_.swap(slots);else slots_.merge(slots);
            key_.swap(key);lastPatch_=std::move(update);height_=height;x_=x;y_=y;rowHeight_=rowHeight;return true;
        };
        // Empty strings also consume keys; bound retained CPU metadata as well as the 16 MiB image.
        const bool reset=slots_.size()+keys.size()>4096;
        if(!pack(reset)&&!pack(true))throw std::runtime_error("NATIVE_TEXT_ATLAS_FULL");
    }
    Frame frame;frame.key=key_;frame.height=height_;
    if(currentAtlas!=key_){
        if(!lastPatch_.baseKey.empty()&&currentAtlas==lastPatch_.baseKey){frame.patch=lastPatch_;const auto box=frame.patch.region;frame.pixels.resize(std::size_t(box.z)*box.w*4);for(int row=0;row<box.w;row++)std::memcpy(frame.pixels.data()+std::size_t(row)*box.z*4,pixels_.data()+(std::size_t(box.y+row)*1024+box.x)*4,std::size_t(box.z)*4);}
        else frame.pixels=pixels_;
    }
    frame.vertices.reserve(labels.size()*6);
    for(std::size_t i=0;i<labels.size();i++){
        const auto& row=labels[i];const auto& slot=slots_.at(keys[i]);frame.ranges.push_back({frame.vertices.size(),0});frame.widths.push_back(slot.advance);if(!slot.width||!slot.height)continue;
        const double x=row.at("x").get<double>()+slot.left,y=row.at("y").get<double>()+slot.top;
        const auto tint=linearColor(row.at("color").get<std::string>(),row.at("alpha").get<float>());
        const std::array<glm::dvec2,4> points={glm::dvec2(x,y),glm::dvec2(x+slot.width/rasterScale,y),glm::dvec2(x+slot.width/rasterScale,y+slot.height/rasterScale),glm::dvec2(x,y+slot.height/rasterScale)};
        const std::array<glm::vec2,4> uv={glm::vec2(slot.x/1024.f,1-slot.y/float(height_)),glm::vec2((slot.x+slot.width)/1024.f,1-slot.y/float(height_)),glm::vec2((slot.x+slot.width)/1024.f,1-(slot.y+slot.height)/float(height_)),glm::vec2(slot.x/1024.f,1-(slot.y+slot.height)/float(height_))};
        for(int index:{0,1,2,0,2,3}){const auto p=gameWorld(points[index].x,points[index].y);EffectVertex vertex;vertex.position={p.x,p.y,p.z};vertex.color={tint.r,tint.g,tint.b,tint.a};vertex.uv={uv[index].x,uv[index].y};frame.vertices.push_back(vertex);}
        frame.ranges.back()[1]=6;
    }
    return frame;
}
}
