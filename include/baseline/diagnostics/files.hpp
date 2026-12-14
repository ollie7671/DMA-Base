#pragma once
#include "baseline/diagnostics/inspection.hpp"
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace baseline::diagnostics {
inline Json read_document(const std::filesystem::path& path,std::uintmax_t limit=16*1024*1024){
    std::ifstream input(path,std::ios::binary);if(!input)throw std::runtime_error("Cannot open diagnostic file");
    std::string data;char buffer[4096];
    while(input){input.read(buffer,sizeof(buffer));auto n=input.gcount();if(data.size()+static_cast<std::size_t>(n)>limit)throw std::runtime_error("Diagnostic file exceeds size limit");data.append(buffer,static_cast<std::size_t>(n));}
    if(!input.eof())throw std::runtime_error("Diagnostic file read failed");
    return Json::parse(data,[](int depth,Json::parse_event_t,Json&){if(depth>32)throw std::invalid_argument("JSON nesting exceeds limit");return true;});
}
inline void write_document(const std::filesystem::path& path,const Json& document){
    const auto text=document.dump();if(text.size()>16*1024*1024)throw std::runtime_error("Diagnostic file exceeds 16 MiB");
    auto temporary=path;temporary+=".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    try{
        {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);if(!output)throw std::runtime_error("Cannot create diagnostic file");output<<text<<'\n';output.flush();if(!output)throw std::runtime_error("Diagnostic write failed");}
#ifdef _WIN32
        if(!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Diagnostic file replacement failed");
#else
        std::filesystem::rename(temporary,path);
#endif
    }catch(...){std::error_code ignored;std::filesystem::remove(temporary,ignored);throw;}
}
inline void schema(const Json& j,const char* format){if(!j.is_object()||j.at("format")!=format||!j.at("version").is_number_integer()||j.at("version")!=1)throw std::invalid_argument("Unsupported diagnostic format/version");}
inline std::vector<Candidate> load_candidates(const std::filesystem::path& path){
    auto j=read_document(path,2*1024*1024);schema(j,"dma-base-candidates");const auto& entries=j.at("candidates");
    if(!entries.is_array()||entries.size()>128)throw std::invalid_argument("Maximum 128 candidates");
    std::vector<Candidate> out;
    for(const auto& entry:entries){auto c=candidate(entry);if(std::any_of(out.begin(),out.end(),[&](const Candidate& v){return v.name==c.name;}))throw std::invalid_argument("Duplicate candidate name");out.push_back(std::move(c));}return out;
}
inline void save_candidates(const std::filesystem::path& path,const std::vector<Candidate>& candidates){
    if(candidates.size()>128)throw std::invalid_argument("Maximum 128 candidates");
    Json entries=Json::array();std::vector<std::string> names;
    for(const auto& c:candidates){if(std::find(names.begin(),names.end(),c.name)!=names.end())throw std::invalid_argument("Duplicate candidate name");names.push_back(c.name);entries.push_back(encode(c));}
    write_document(path,{{"format","dma-base-candidates"},{"version",1},{"candidates",entries}});
}
}
