#include "GraphCompiler.h"
#include <functional>
#include <set>
#include <stdexcept>

namespace altang {
std::string parameterUniform(std::string_view id) {
    if(id.empty()||id.size()>256) throw std::runtime_error("GRAPH_PARAMETER_ID");
    constexpr char hex[]="0123456789ABCDEF";
    std::string result="m_";
    for(unsigned char c:id) { result+=hex[c>>4]; result+=hex[c&15]; }
    return result;
}
GraphProgram compileUnlitGraph(const Json& graph,std::string_view vertex,std::string_view fragment) {
    if(graph.at("graphSchemaVersion")!=1||!graph.at("nodes").is_array()||!graph.at("edges").is_array()||
       graph.at("nodes").empty()||graph.at("nodes").size()>128||graph.at("edges").size()>256) throw std::runtime_error("GRAPH_SCHEMA");
    std::map<std::string,const Json*> nodes;
    std::map<std::string,std::pair<std::string,std::string>> inputs;
    std::string output;
    for(const auto& n:graph.at("nodes")) {
        const auto id=n.at("id").get<std::string>(), type=n.at("type").get<std::string>();
        if(id.empty()||!nodes.emplace(id,&n).second||n.at("version")!=1) throw std::runtime_error("GRAPH_NODE_ID_VERSION");
        if(type!="ColorParameter"&&type!="ComponentMask"&&type!="UnlitOutput") throw std::runtime_error("GRAPH_UNSUPPORTED_NODE:"+type);
        if(type=="UnlitOutput") {if(!output.empty())throw std::runtime_error("GRAPH_MULTIPLE_OUTPUT");output=id;}
    }
    if(output.empty())throw std::runtime_error("GRAPH_MISSING_OUTPUT");
    for(const auto& e:graph.at("edges")) {
        auto from=e.at("from").at("node").get<std::string>(),to=e.at("to").at("node").get<std::string>();
        auto pin=e.at("from").at("pin").get<std::string>(),input=e.at("to").at("pin").get<std::string>();
        if(!nodes.contains(from)||!nodes.contains(to))throw std::runtime_error("GRAPH_EDGE_REFERENCE");
        const auto ft=nodes.at(from)->at("type").get<std::string>(),tt=nodes.at(to)->at("type").get<std::string>();
        if(!((ft=="ColorParameter"&&pin=="value")||(ft=="ComponentMask"&&pin=="result"))||
           !((tt=="ComponentMask"&&input=="value")||(tt=="UnlitOutput"&&input=="color")))throw std::runtime_error("GRAPH_PIN");
        if(!inputs.emplace(to,std::pair{from,pin}).second)throw std::runtime_error("GRAPH_MULTIPLE_INPUT");
    }
    struct Value {std::string expression;int width;};
    std::map<std::string,Value> values;
    std::set<std::string> visiting;
    GraphProgram program;program.vertex=vertex;program.sourceMap=Json::array();
    std::string declarations,body;
    int line=0;
    std::function<Value(const std::string&)> emit=[&](const std::string& id)->Value {
        if(values.contains(id))return values.at(id);
        if(!visiting.insert(id).second)throw std::runtime_error("GRAPH_CYCLE");
        const auto& n=*nodes.at(id);const auto type=n.at("type").get<std::string>();
        Value value;
        if(type=="ColorParameter") {
            const auto parameter=n.at("data").at("parameterId").get<std::string>();
            auto uniform=parameterUniform(parameter);
            if(program.parameters.emplace(parameter,uniform).second)declarations+="uniform vec4 "+uniform+";\n";
            value={uniform,4};
        } else {
            if(!inputs.contains(id))throw std::runtime_error("GRAPH_MISSING_INPUT:"+id);
            const auto input=emit(inputs.at(id).first);
            if(type=="ComponentMask") {
                const auto& parts=n.at("data").at("components");
                if(input.width!=4||!parts.is_array()||parts.size()!=3)throw std::runtime_error("GRAPH_TYPE");
                std::string mask;
                for(const auto& p:parts) {const auto s=p.get<std::string>();if(s.size()!=1||std::string("xyzw").find(s)==std::string::npos)throw std::runtime_error("GRAPH_COMPONENT");mask+=s;}
                // Number after recursion, so emitted local names remain unique.
                value={"n"+std::to_string(values.size()),3};
                body+="vec3 "+value.expression+"="+input.expression+"."+mask+";\n";
                program.sourceMap.push_back({{"nodeId",id},{"bodyLine",++line}});
            } else {
                if(input.width!=3)throw std::runtime_error("GRAPH_OUTPUT_TYPE");
                value=input;
                body+="o_Color=vec4(clamp("+input.expression+",0.0,1.0),1.0);\n";
                program.sourceMap.push_back({{"nodeId",id},{"bodyLine",++line}});
            }
        }
        visiting.erase(id);values.emplace(id,value);return value;
    };
    emit(output);
    for(const auto& [id,node]:nodes) { (void)node;emit(id); }
    const auto end=fragment.find("layout(location=0) out vec4 o_Color;");
    if(end==std::string_view::npos)throw std::runtime_error("GRAPH_REFERENCE_TEMPLATE");
    std::string header(fragment.substr(0,end));
    const auto old="uniform vec4 "+parameterUniform("MM_Unlit_color")+";";
    const auto at=header.find(old);if(at==std::string::npos)throw std::runtime_error("GRAPH_REFERENCE_PARAMETER");
    header.erase(at,old.size());
    program.fragment=header+declarations+"layout(location=0) out vec4 o_Color;\nvoid main(){\n"+body+"}\n";
    return program;
}
}
