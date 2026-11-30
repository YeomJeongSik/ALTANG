#include "app/Application.h"
#include "app/WebPlayer.h"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <windows.h>

namespace {
void reportFailure(const char* error,bool showDialog) noexcept {
    try {
        std::filesystem::path logPath;
        wchar_t local[32768]{};
        const DWORD count=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
        const auto folder=(count&&count<32768?std::filesystem::path(local):std::filesystem::temp_directory_path())/L"ALTANG/Logs";
        try {
            std::filesystem::create_directories(folder);
            const auto candidate=folder/L"startup-error.log";
            std::ofstream log(candidate,std::ios::binary|std::ios::trunc);
            SYSTEMTIME now{};GetSystemTime(&now);
            wchar_t executable[32768]{};GetModuleFileNameW(nullptr,executable,32768);
            const auto path=std::filesystem::path(executable).u8string();
            log<<std::setfill('0')<<std::setw(4)<<now.wYear<<'-'<<std::setw(2)<<now.wMonth<<'-'<<std::setw(2)<<now.wDay
               <<'T'<<std::setw(2)<<now.wHour<<':'<<std::setw(2)<<now.wMinute<<':'<<std::setw(2)<<now.wSecond<<"Z\nExecutable: "
               <<reinterpret_cast<const char*>(path.c_str())<<"\nALTANG: "<<error<<'\n';
            log.flush();if(log)logPath=candidate;
        } catch (...) {}
        if(!logPath.empty()){const auto path=logPath.u8string();std::cerr<<"Log: "<<reinterpret_cast<const char*>(path.c_str())<<'\n';}
        if(showDialog){
            const int length=MultiByteToWideChar(CP_UTF8,0,error,-1,nullptr,0);
            std::wstring detail(length>0?length:1,L'\0');
            if(length>0)MultiByteToWideChar(CP_UTF8,0,error,-1,detail.data(),length);
            if(!detail.empty()&&detail.back()==L'\0')detail.pop_back();
            const auto message=L"ALTANG을 실행하는 중 오류가 발생했습니다.\n\n"+detail+
                (logPath.empty()?std::wstring(L"\n\n오류 로그를 저장하지 못했습니다."):L"\n\n오류 로그:\n"+logPath.wstring());
            MessageBoxW(nullptr,message.c_str(),L"ALTANG 실행 오류",MB_OK|MB_ICONERROR);
        }
    } catch (...) {if(showDialog)MessageBoxW(nullptr,L"ALTANG 실행 중 오류가 발생했습니다. 오류 로그를 저장하지 못했습니다.",L"ALTANG 실행 오류",MB_OK|MB_ICONERROR);}
}
}

int main(int argc, char* argv[]) {
    const bool smokeTest = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    const bool baselineProof = argc == 2 && std::string_view(argv[1]) == "--baseline-test";
    const bool webProof = argc == 2 && std::string_view(argv[1]) == "--web-ui-test";
    const bool startupCheck = argc == 2 && std::string_view(argv[1]) == "--startup-check";
    if (argc > 1 && !smokeTest && !baselineProof && !webProof && !startupCheck) {
        std::cerr << "Usage: altang_player [--smoke-test|--baseline-test|--web-ui-test|--startup-check]\n";
        return 2;
    }
    try {
        if(smokeTest||baselineProof)return altang::Application{}.run(smokeTest,baselineProof);
        return altang::runWebPlayer(webProof,startupCheck);
    } catch (const std::exception& error) {
        std::cerr << "ALTANG: " << error.what() << '\n';
        reportFailure(error.what(),argc==1);
        return 1;
    }
}
