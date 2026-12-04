#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include "ModelImport.h"
#include "GraphCompiler.h"
#include "RenderMath.h"
#include "Environment.h"
#include <memory>
#include <map>
#include <cmath>

namespace altang {
enum class ResourceDomain{Game,Editor};
inline constexpr std::size_t gameRenderReserveBytes=8294400ull*8*9*2+4096ull*4096*8+16777216;
inline constexpr std::size_t editorGpuBudgetBytes=128ull*1024*1024;
struct RenderStats {std::size_t buffers{},programs{},textures{},framebuffers{},renderbuffers{},vertexArrays{},samplers{},gpuBytes{},gameBytes{},editorBytes{};bool operator==(const RenderStats&)const=default;};
struct RenderPeaks{std::size_t game{},editor{},total{};};
RenderStats renderStats();
RenderPeaks renderPeaks();
class Program {
public:
    Program(std::string_view vertex,std::string_view fragment,std::string_view layout="Surface",const Json& parameters=Json::object());
    ~Program();
    Program(const Program&)=delete; Program& operator=(const Program&)=delete;
    GLuint id() const {return id_;}
    GLint uniform(const char* name) const {const auto found=uniforms_.find(name);return found==uniforms_.end()?-1:found->second;}
    const Json& reflection()const{return reflection_;}
private:
    friend class Renderer;struct PendingLink{};
    Program(std::string_view vertex,std::string_view fragment,PendingLink);
    static std::unique_ptr<Program> prepare(std::string_view vertex,std::string_view fragment);
    void finishLink(std::string_view layout,const Json& parameters=Json::object());
    GLuint id_{};Json reflection_;std::map<std::string,GLint,std::less<>> uniforms_;
};
class Mesh {
public:
    explicit Mesh(const ModelAsset& model,ResourceDomain domain=ResourceDomain::Game,const RigPose* pose=nullptr,const Mesh* source=nullptr);
    ~Mesh();
    Mesh(const Mesh&)=delete;Mesh& operator=(const Mesh&)=delete;
    void draw(std::optional<std::uint32_t> slot={})const;
    void drawWire()const;
    std::vector<SurfaceVertex> surfaceVertices()const;
    void updatePose(const RigPose& pose);
    int windingParity()const{return windingParity_;}
    void releaseWire()const noexcept;
    std::size_t wireVertices()const;
    std::size_t triangles()const{return count_/3;}
    std::size_t materialSlots()const;
    const std::array<glm::vec3,2>& bounds()const{return bounds_;}
    std::size_t slotTriangles(std::uint32_t slot)const;
    bool hasUV0()const{return hasUV0_;}bool hasTangentFrame()const{return hasTangentFrame_;}
private:struct SkinSource;struct Topology;std::shared_ptr<SkinSource> skin_;std::shared_ptr<Topology> topology_;
    std::array<glm::vec3,2> bounds_{glm::vec3(INFINITY),glm::vec3(-INFINITY)};int windingParity_{1};std::size_t vertexCount_{};GLuint vao_{},vbo_{};GLsizei count_{};std::size_t bytes_{};bool hasUV0_{},hasTangentFrame_{};ResourceDomain domain_;
};
class RenderTarget {
public:
    RenderTarget(int width,int height,ResourceDomain domain=ResourceDomain::Game,int samples=1);
    ~RenderTarget();
    RenderTarget(const RenderTarget&)=delete;RenderTarget& operator=(const RenderTarget&)=delete;
    GLuint texture()const{return color_;}GLuint fbo()const{return fbo_;}
    int width()const{return width_;}int height()const{return height_;}
    int samples()const{return samples_;}
    std::vector<std::uint8_t> pixels()const;
    void pixels(std::span<std::uint8_t> destination,bool topDown=false)const;
private:friend class Renderer;RenderTarget(int width,int height,ResourceDomain domain,int samples,bool depth,bool sampledDepth=false);GLuint fbo_{},color_{},depth_{},msFbo_{},msColor_{},msDepth_{};int width_{},height_{},samples_{1};std::size_t bytes_{};ResourceDomain domain_;bool sampledDepth_{};std::unique_ptr<RenderTarget> linear_,opaque_;
};
class PixelStream {
public:
    ~PixelStream();
    void reset();
    void read(const RenderTarget& target,std::span<std::uint8_t> output,Json& frame,const std::string& scope,bool immediate,bool topDown);
private:
    struct Slot{GLuint buffer{};GLsync fence{};std::size_t bytes{};Json frame;};
    std::array<Slot,2> slots_;std::string scope_;std::uint64_t serial_{};
};
// shortcut: Sampler variants own separate textures; split storage if variants exhaust the shared image budget.
class Texture {
public:
    Texture(const Json& view,const Json& sampler,std::string_view pixels,ResourceDomain domain=ResourceDomain::Editor);
    ~Texture();
    Texture(const Texture&)=delete;Texture& operator=(const Texture&)=delete;
    GLuint id()const{return id_;}GLuint sampler()const{return sampler_;}
    const std::string& role()const{return role_;}
private:
    GLuint id_{},sampler_{};std::size_t bytes_{};ResourceDomain domain_;std::string role_;
};
enum class AlphaMode{Opaque,Mask,Blend};
class EnvironmentTexture {
public:explicit EnvironmentTexture(const EnvironmentData& data);~EnvironmentTexture();EnvironmentTexture(const EnvironmentTexture&)=delete;EnvironmentTexture& operator=(const EnvironmentTexture&)=delete;GLuint id()const{return id_;}
private:GLuint id_{};std::size_t bytes_{};
};
struct EnvironmentView{const EnvironmentTexture* texture{};float rotation{},exposure{};glm::mat3 rotationMatrix{1};float intensity{1};};
struct SurfaceParameter {std::string name;GLenum type{};GLint integer{};std::vector<float> value;std::shared_ptr<const Texture> image;bool normal{};};
struct Surface {
    std::vector<SurfaceParameter> parameters;
    std::array<std::shared_ptr<const Texture>,7> images;
    glm::vec4 color{.35f,.65f,.85f,1};
    glm::vec3 emission{0};float metallic{},roughness{.5f},ao{1},normalStrength{1},heightScale{},heightBias{},cutoff{.5f},refractionPixels{};
    glm::vec2 tiling{1},offset{0};
    AlphaMode alpha{AlphaMode::Opaque};bool generic{},pbr{true},checker{},mip{true},flipGreen{},doubleSided{true},legacy{},wood{};float specular{.32f},shininess{72},reflection{.16f};
};
struct EffectBatch{std::span<const EffectVertex> vertices;bool clipField{},additive{},depth{true},surfaceOffset{},painterOrder{},beforeMeshes{};};
struct RenderItem {const Mesh* mesh{};glm::mat4 model{1};Surface surface;const Program* program{};std::optional<std::uint32_t> materialSlot;const Mesh* shadowMesh{};bool visible{true},castShadow{true},wire{};std::optional<glm::mat3> normalMatrix;float modelParity{};std::optional<std::array<glm::vec3,2>> worldBounds;};
struct SubmissionStats{std::size_t draws{},viewUpdates{},textureBinds{};bool opaqueCopied{};};
class Renderer {
public:
    explicit Renderer(const std::filesystem::path& resourceRoot);
    ~Renderer();
    Renderer(const Renderer&)=delete;Renderer& operator=(const Renderer&)=delete;
    void render(RenderTarget& target,const std::vector<RenderItem>& items,const SceneView& view,std::span<const EffectBatch> effects={},bool deferOutput=false,const EnvironmentView* environment=nullptr);
    void composeUI(RenderTarget& target,const SceneView& view,std::span<const EffectVertex> vertices,std::string_view atlasKey,int atlasHeight,std::string_view pixels={},const AtlasPatch* patch=nullptr);
    void present(const RenderTarget& target,int width,int height);
    void presentRegion(const RenderTarget& target,int width,int height,glm::ivec4 region);
    std::unique_ptr<RenderTarget> prepareTarget(int width,int height,ResourceDomain domain=ResourceDomain::Game,int samples=1,std::unique_ptr<RenderTarget>* inactive=nullptr);
    SubmissionStats submissionStats()const{return submissionStats_;}
    const Program& unlit()const{return *unlit_;}
    const Program& pbr()const{return *pbr_;}
    const Program& legacy()const{return *legacy_;}
    const Program& effect()const{return *effect_;}
private:
    std::unique_ptr<Program> unlit_,pbr_,depth_,output_,legacy_,legacyDepth_,effect_,sky_;
    int shadowSize_{2048};
    GLuint uiAtlas_[2]{};unsigned uiAtlasIndex_{};int uiAtlasHeight_{};std::string uiAtlasKey_;glm::ivec4 uiAtlasDirtyRegion_{};
    void finish(RenderTarget& target);
    void prepareShadow(int size);
    GLuint white_{},black_{},normal_{},checker_{},shadowTexture_{},shadowFbo_{},emptyVao_{},mipSampler_{},noMipSampler_{},fxVao_{},fxBuffer_{};
    struct DrawState{GLuint program{},opaqueColor{},opaqueDepth{};const EnvironmentView* environment{};std::array<GLuint,9> textures{},samplers{};DrawState(){textures.fill(~GLuint{});samplers.fill(~GLuint{});}};
    SubmissionStats submissionStats_;std::vector<bool> cameraVisibility_;
    void draw(const RenderItem& item,const SceneView& view,const glm::mat4& projection,const glm::mat4& camera,const glm::mat4& light,bool depth,glm::vec2 resolution,DrawState& state);
};
}
