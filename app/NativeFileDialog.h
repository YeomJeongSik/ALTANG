#pragma once
#include <windows.h>
#include <commdlg.h>
#include <array>
#include <filesystem>
#include <optional>
#include <stdexcept>

namespace altang {
inline std::optional<std::filesystem::path> nativeFileDialog(HWND owner,bool save,const wchar_t* filter){
    std::array<wchar_t,32768> name{};OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=owner;ofn.lpstrFilter=filter;ofn.lpstrFile=name.data();ofn.nMaxFile=static_cast<DWORD>(name.size());ofn.lpstrDefExt=save?L"altang":nullptr;ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(save?GetSaveFileNameW(&ofn):GetOpenFileNameW(&ofn))return std::filesystem::path(name.data());if(CommDlgExtendedError())throw std::runtime_error("FILE_DIALOG_FAILED");return {};
}
}
