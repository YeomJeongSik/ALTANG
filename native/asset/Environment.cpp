#include "Environment.h"
#include "exr.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <memory>
#include <stdexcept>
namespace altang {
namespace {
void require(bool ok,const char* code){if(!ok)throw std::runtime_error(code);}
struct Budget {
    struct alignas(std::max_align_t) Header{std::size_t size;};
    std::size_t bytes{};std::stop_token stop;
    static void* allocate(void* user,std::size_t size)noexcept{auto& self=*static_cast<Budget*>(user);constexpr std::size_t limit=192ull*1024*1024;if(self.stop.stop_requested()||size>limit-self.bytes)return nullptr;auto* head=static_cast<Header*>(std::malloc(sizeof(Header)+size));if(!head)return nullptr;head->size=size;self.bytes+=size;return head+1;}
    static void release(void* user,void* memory)noexcept{if(!memory)return;auto* head=static_cast<Header*>(memory)-1;static_cast<Budget*>(user)->bytes-=head->size;std::free(head);}
};
}
EnvironmentData decodeEnvironment(std::string_view bytes,std::string_view name,std::stop_token stop){
    require(!bytes.empty()&&bytes.size()<=32ull*1024*1024,"ENVIRONMENT_SOURCE_LIMIT");require(!name.empty()&&name.size()<=1024,"ENVIRONMENT_LABEL");
    Budget budget{{},stop};const exr_allocator allocator{&budget,Budget::allocate,Budget::release};
    auto checked=[&](exr_result code){if(stop.stop_requested())throw std::runtime_error("ENVIRONMENT_CANCELLED");if(code!=EXR_SUCCESS)throw std::runtime_error(std::string("ENVIRONMENT_DECODE:")+exr_result_string(code));};
    exr_reader* raw=nullptr;checked(exr_reader_open_memory(bytes.data(),bytes.size(),&allocator,&raw));std::unique_ptr<exr_reader,decltype(&exr_reader_close)> reader(raw,exr_reader_close);checked(exr_reader_parse_header(raw));
    require(exr_reader_num_parts(raw)==1,"ENVIRONMENT_SINGLE_PART_REQUIRED");const auto* header=exr_reader_part_header(raw,0);require(header&&header->part_type==EXR_PART_SCANLINE&&!header->tiled,"ENVIRONMENT_SCANLINE_REQUIRED");
    const auto width=std::int64_t(header->data_window.max_x)-header->data_window.min_x+1,height=std::int64_t(header->data_window.max_y)-header->data_window.min_y+1;
    require(width>=2&&width<=2048&&height>=1&&width==height*2,"ENVIRONMENT_LATLONG_DIMENSIONS");require(header->compression>=EXR_COMPRESSION_NONE&&header->compression<=EXR_COMPRESSION_PIZ,"ENVIRONMENT_COMPRESSION_UNSUPPORTED");require(header->num_channels==3||header->num_channels==4,"ENVIRONMENT_RGB_REQUIRED");
    if(header->has_chromaticities){constexpr float expected[]={.64f,.33f,.30f,.60f,.15f,.06f,.3127f,.3290f};for(int i=0;i<8;i++)require(std::isfinite(header->chromaticities[i])&&std::abs(header->chromaticities[i]-expected[i])<.0002f,"ENVIRONMENT_CHROMATICITIES_UNSUPPORTED");}
    std::array<int,4> channels{-1,-1,-1,-1};
    for(int i=0;i<header->num_channels;i++){const auto& channel=header->channels[i];require(channel.x_sampling==1&&channel.y_sampling==1&&(channel.pixel_type==EXR_PIXEL_HALF||channel.pixel_type==EXR_PIXEL_FLOAT),"ENVIRONMENT_CHANNEL_TYPE");int index=std::strcmp(channel.name,"R")==0?0:std::strcmp(channel.name,"G")==0?1:std::strcmp(channel.name,"B")==0?2:std::strcmp(channel.name,"A")==0?3:-1;require(index>=0&&channels[index]<0,"ENVIRONMENT_CHANNEL_NAME");channels[index]=i;}require(channels[0]>=0&&channels[1]>=0&&channels[2]>=0,"ENVIRONMENT_RGB_REQUIRED");
    struct Part {exr_part value{};const exr_allocator* allocator;~Part(){exr_part_free(allocator,&value);}} part{{},&allocator};checked(exr_reader_read_part(raw,0,&part.value));require(!part.value.is_deep&&part.value.width==width&&part.value.height==height,"ENVIRONMENT_DECODE_DIMENSIONS");
    EnvironmentData result;result.width=int(width);result.height=int(height);result.compression=int(header->compression);result.rgba.resize(std::size_t(width)*height,{0,0,0,1});std::vector<float> line(std::size_t(width),0);
    for(int c=0;c<4;c++)if(channels[c]>=0){const auto index=channels[c];for(int y=0;y<height;y++){if(stop.stop_requested())throw std::runtime_error("ENVIRONMENT_CANCELLED");const auto offset=std::size_t(y)*width;
        if(header->channels[index].pixel_type==EXR_PIXEL_HALF)exr_half_to_float(static_cast<const std::uint16_t*>(part.value.images[index])+offset,line.data(),std::size_t(width));else std::memcpy(line.data(),static_cast<const float*>(part.value.images[index])+offset,std::size_t(width)*sizeof(float));
        for(int x=0;x<width;x++){const auto value=line[x];require(std::isfinite(value),"ENVIRONMENT_NONFINITE");require(std::abs(value)<=1e30f,"ENVIRONMENT_VALUE_RANGE");result.rgba[offset+x][c]=value;}}}
    const auto hash=sha256(bytes);result.asset={{"id","environment_"+hash},{"kind","Environment"},{"encoding","base64"},{"data",base64(bytes)},{"metadata",{{"sourceSHA256",hash},{"sourceLabel",std::string(name)},{"mime","image/x-exr"},{"byteLength",bytes.size()},{"width",width},{"height",height}}}};return result;
}
EnvironmentData environmentFromAsset(const Json& asset,std::stop_token stop){
    require(asset.at("kind")=="Environment"&&asset.at("encoding")=="base64","ENVIRONMENT_ASSET");const auto& meta=asset.at("metadata");auto result=decodeEnvironment(unbase64(asset.at("data").get_ref<const std::string&>()),meta.at("sourceLabel").get<std::string>(),stop);
    require(result.asset.at("metadata")==meta,"ENVIRONMENT_METADATA_MISMATCH");result.asset["id"]=asset.at("id");return result;
}
}
