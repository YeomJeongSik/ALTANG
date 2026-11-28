#include "ModelImport.h"
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace altang;
void check(bool value){if(!value)throw std::runtime_error("MODEL_TEST");}
ModelAsset obj(const std::string& text){return importModel({reinterpret_cast<const std::byte*>(text.data()),text.size()},"fixture.obj");}
int main(int argc,char** argv){try{
    if(argc==3){
        const auto fixtures=parseJson(readFile(argv[2]));check(!fixtures.at("cases").empty());
        for(const auto& sample:fixtures.at("cases")){
            const auto& asset=sample.at("asset");const auto before=canonical(asset);const auto descriptor=sceneMeshModelJson(asset);const auto model=modelFromJson(descriptor);
            check(sha256(canonical(descriptor))==sample.at("expectedModelSHA256").get<std::string>()&&model.vertices.size()==sample.at("vertices").get<std::size_t>()&&model.indices.size()==sample.at("indices").get<std::size_t>()&&canonical(asset)==before);
            auto rejects=[](Json input){try{(void)sceneMeshModelJson(input);return false;}catch(const std::exception&){return true;}};
            auto bad=asset;bad["metadata"]["payloadSHA256"]=std::string(64,'0');check(rejects(bad));
            bad=asset;bad["data"]["attributes"]["position"]["byteStride"]=0;bad["metadata"]["payloadSHA256"]=contentHash("mesh","1",bad["data"]);check(rejects(bad));
            bad=asset;bad["data"]["submeshes"][0]["indexOffset"]=3;bad["metadata"]["payloadSHA256"]=contentHash("mesh","1",bad["data"]);check(rejects(bad));
        }
    }
    const std::string vertices="v 0 0 0\nv 2 0 0\nv 2 2 0\nv 1 1 0\nv 0 2 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt .5 .5\nvt 0 1\n";
    const auto triangle=obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n");check(triangle.indices.size()==3&&!triangle.hasUV0&&!triangle.hasTangentFrame);
    {const std::string source="v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";const auto bytes=std::as_bytes(std::span(source.data(),source.size()));
    const auto y=importModel(bytes,"fixture.Obj",{2,false}),z=importModel(bytes,"fixture.OBJ",{2,true});
    check(y.vertices[2].position==std::array<float,3>{0,2,0}&&z.vertices[2].position==std::array<float,3>{0,0,-2});check(z.vertices[2].normal==std::array<float,3>{0,1,0});
    check(z.sourceBytes==source&&z.sourceSHA256==y.sourceSHA256&&z.provenance["objOptions"]["upAxis"]=="Z");
    for(double scale:{0.,-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){bool rejected=false;try{importModel(bytes,"fixture.obj",{scale,false});}catch(...){rejected=true;}check(rejected);}
    std::stop_source stop;stop.request_stop();bool cancelled=false;try{importModel(bytes,"fixture.obj",{},stop.get_token());}catch(const std::exception& error){cancelled=std::string(error.what())=="MODEL_CANCELLED";}check(cancelled);}
    {const std::string source="mtllib \xec\x9e\xac\xec\xa7\x88\x5f\xec\x9b\x90\xeb\xb3\xb8.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",name="\xec\x9b\x90\xeb\xb3\xb8\x5f\xeb\xaa\xa8\xeb\x8d\xb8.Obj";const auto model=importModel(std::as_bytes(std::span(source.data(),source.size())),name);check(model.sourceName==name&&model.dependencies==std::vector<std::string>{"\xec\x9e\xac\xec\xa7\x88\x5f\xec\x9b\x90\xeb\xb3\xb8.mtl"}&&modelFromJson(modelJson(model)).sourceName==name);}
    {auto current=triangle;const auto before=canonical(modelJson(current));bool rejected=false;
     try{current=obj("not a valid OBJ");}catch(const std::exception&){rejected=true;}
     check(rejected&&canonical(modelJson(current))==before);}
    const auto descriptor=modelJson(triangle);auto rejects=[](const Json& data){try{modelFromJson(data);return false;}catch(const std::exception&){return true;}};
    for(const char* field:{"indices","triangleSlots"})for(const Json bad:Json::array({.5,-4294967296ll,4294967296ull})){auto data=descriptor;data[field][0]=bad;check(rejects(data));}
    for(const char* attribute:{"position","normal","uv","tangent"}){auto data=descriptor;data["vertices"][0][attribute].push_back(0);check(rejects(data));}
    {auto data=descriptor;Json object=Json::object();for(std::size_t i=0;i<data["vertices"].size();i++)object["v"+std::to_string(i)]=data["vertices"][i];data["vertices"]=std::move(object);check(rejects(data));}
    for(int i=0;i<3;i++){auto source="v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n#"+std::string(i,'x');check(modelFromJson(modelJson(obj(source))).sourceBytes==source);}
    const auto concave=obj(vertices+"f 1/1 2/2 3/3 4/4 5/5\n");check(concave.indices.size()==9&&concave.hasUV0&&concave.hasTangentFrame);
    const auto restored=modelFromJson(modelJson(concave));check(restored.indices==concave.indices&&restored.sourceBytes==vertices+"f 1/1 2/2 3/3 4/4 5/5\n");
    {auto large=concave;large.vertices.resize(jsonEventLimit/26+1,concave.vertices.front());bool rejected=false;try{modelJson(large);}catch(const std::exception&){rejected=true;}check(rejected);}
    auto invalidFrame=modelJson(concave);invalidFrame["vertices"][0]["tangent"]={0,0,0,1};bool badFrame=false;try{modelFromJson(invalidFrame);}catch(...){badFrame=true;}check(badFrame);
    auto legacy=modelJson(concave);legacy.erase("hasUV0");legacy.erase("hasTangentFrame");check(!modelFromJson(legacy).hasTangentFrame);
    const auto degenerateUv=obj("v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 3/1\n");check(degenerateUv.hasUV0&&!degenerateUv.hasTangentFrame);
    auto encoded=modelJson(concave);encoded["sourceBase64"]="YR==";bool invalidSource=false;try{modelFromJson(encoded);}catch(...){invalidSource=true;}check(invalidSource);
    encoded=modelJson(concave);encoded["sourceSHA256"]=std::string(64,'0');invalidSource=false;try{modelFromJson(encoded);}catch(...){invalidSource=true;}check(invalidSource);
    bool rejected=false;try{obj("v 0 0 0\nv 2 2 0\nv 2 0 0\nv 0 2 0\nf 1 2 3 4\n");}catch(const std::exception&){rejected=true;}check(rejected);
    rejected=false;try{obj("v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4\n");}catch(const std::exception&){rejected=true;}check(rejected);
    check(argc==2||argc==3);const auto bytes=readFile(argv[1]);const auto fbx=importModel({reinterpret_cast<const std::byte*>(bytes.data()),bytes.size()},"provided-static-7400.fbx");
    check(fbx.sourceSHA256=="3f041a8b9ad3f447494b0228a1533c9cbe8888bfdf6a611deb109a4a9606c345");
    check(fbx.provenance["sourceFaces"]==6&&fbx.provenance["logicalControlPoints"]==16);
    check(fbx.indices.size()==36&&fbx.materials.size()==2);
    const std::array<std::uint32_t,6> slots={1,0,0,0,0,1};for(std::size_t face=0;face<6;face++)for(std::size_t t=0;t<2;t++)check(fbx.triangleSlots[face*2+t]==slots[face]);
    check(modelFromJson(modelJson(fbx)).sourceBytes==bytes);
    std::cout<<"PASS OBJ negative indices/UV/concave polygon, invalid face rejection, static FBX axis/unit/slots and descriptor roundtrip\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
