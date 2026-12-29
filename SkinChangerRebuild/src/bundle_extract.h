#pragma once
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstring>
#include "bundle_version.h"
#pragma comment(lib, "shell32.lib")

namespace skinchanger {
inline bool prepare_bundle(std::string& root, std::string& error) {
    namespace fs = std::filesystem;
    char local[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, local))) {
        error = "Nao foi possivel localizar a pasta local do Windows."; return false;
    }
    fs::path dest = fs::path(local) / "UltraSkinChanger" / (std::string("package-") + ULTRA_BUNDLE_VERSION);
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\UltraSkinChangerBundleExtract");
    if (!mutex) { error = "Falha ao iniciar instalacao dos recursos."; return false; }
    DWORD wait = WaitForSingleObject(mutex, 60000);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) { CloseHandle(mutex); error="Tempo esgotado ao preparar os recursos."; return false; }
    bool ok = false;
    try {
        const auto marker = dest / ".complete";
        if (!fs::exists(marker)) {
            HRSRC resource=FindResourceW(nullptr, MAKEINTRESOURCEW(301), MAKEINTRESOURCEW(10));
            HGLOBAL data=resource ? LoadResource(nullptr,resource) : nullptr;
            const auto* begin=data ? static_cast<const unsigned char*>(LockResource(data)) : nullptr;
            size_t size=resource ? SizeofResource(nullptr,resource) : 0;
            if (!begin || size < 12 || std::memcmp(begin,"ULTRAPK1",8)!=0) throw std::runtime_error("Pacote interno invalido");
            const unsigned char* cur=begin+8; const unsigned char* end=begin+size;
            auto read=[&](void* out,size_t n){ if (n>size_t(end-cur)) throw std::runtime_error("Pacote interno truncado"); std::memcpy(out,cur,n); cur+=n; };
            uint32_t count=0; read(&count,4); if(count>10000)throw std::runtime_error("Pacote interno invalido");
            fs::create_directories(dest);
            for(uint32_t i=0;i<count;++i) {
                uint32_t n=0; uint64_t len=0; read(&n,4); read(&len,8);
                if (!n || n>4096 || n>size_t(end-cur)) throw std::runtime_error("Nome de recurso invalido");
                std::string name(reinterpret_cast<const char*>(cur),n); cur+=n;
                if (len>uint64_t(end-cur) || name.find("..")!=std::string::npos || name.find(':')!=std::string::npos || name[0]=='/' || name[0]=='\\') throw std::runtime_error("Caminho de recurso invalido");
                fs::path file=dest / fs::path(name); fs::create_directories(file.parent_path());
                std::ofstream out(file,std::ios::binary|std::ios::trunc);
                if(!out || !out.write(reinterpret_cast<const char*>(cur),static_cast<std::streamsize>(len))) throw std::runtime_error("Falha ao gravar recurso");
                out.close(); if(!out)throw std::runtime_error("Falha ao finalizar recurso"); cur+=size_t(len);
            }
            if (cur!=end)throw std::runtime_error("Pacote interno inconsistente");
            std::ofstream done(marker,std::ios::binary); done << ULTRA_BUNDLE_VERSION; done.close();
            if(!done)throw std::runtime_error("Falha ao concluir extracao");
        }
        root=dest.string(); ok=true;
    } catch (const std::exception& e) { error=e.what(); }
    ReleaseMutex(mutex); CloseHandle(mutex); return ok;
}
}
