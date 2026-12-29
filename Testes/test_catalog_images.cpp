#include "catalog.h"
#include "textures.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
void write(const fs::path& path, const std::string& bytes) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(bytes.data(), bytes.size());
    require(bool(stream), "fixture write failed");
}
int main(int argc, char** argv) {
    const auto dir = fs::temp_directory_path() /
        ("skinchanger-regression-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    int failures = 0;
    auto test = [&](const char* name, auto run) {
        try { run(); std::cout << "PASS: " << name << '\n'; }
        catch (const std::exception& error) {
            ++failures; std::cerr << "FAIL: " << name << ": " << error.what() << '\n';
        }
    };
    const std::string header = "categoria,arma,nome,item_id\r\n";
    const std::string row = "arma,TEST WEAPON,Test skin,123\r\n";
    test("catalog reload replaces records", [&] {
        write(dir / "skins_catalogo.csv", header + row);
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "initial load failed");
        require(skinchanger::load_catalog(catalog, dir.string()), "reload failed");
        require(catalog.entries.size() == 1 && catalog.entries[0].skins.size() == 1,
                "reload duplicated entries");
    });
    test("weapon subtype ignores case and whitespace", [&] {
        write(dir / "skins_armas_novas.csv", "arma,sub_type\r\ntest weapon,550\r\n");
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "load failed");
        require(catalog.entries[0].category == skinchanger::Category::Pistol,
                "authoritative subtype ignored");
    });
    test("invalid reload preserves previous catalog", [&] {
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "initial load failed");
        write(dir / "skins_catalogo.csv", "wrong,columns\r\n1,2\r\n");
        require(!skinchanger::load_catalog(catalog, dir.string()), "invalid catalog accepted");
        require(catalog.entries.size() == 1 && catalog.entries[0].skins[0].item_id == 123,
                "old catalog lost");
    });
    test("numeric IDs reject negative and partial values", [&] {
        write(dir / "skins_catalogo.csv", header + row +
              "arma,TEST WEAPON,Bad negative,-1\r\narma,TEST WEAPON,Bad suffix,456junk\r\n");
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "load failed");
        require(catalog.entries[0].skins.size() == 1, "invalid ID accepted");
    });
    test("truncated quoted CSV preserves previous catalog", [&] {
        write(dir / "skins_catalogo.csv", header + row);
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "initial load failed");
        write(dir / "skins_catalogo.csv", header + row + "arma,TEST WEAPON,\"unfinished,456");
        require(!skinchanger::load_catalog(catalog, dir.string()), "truncated CSV accepted");
        require(catalog.entries.size()==1 && catalog.entries[0].skins.size()==1,
                "previous catalog lost");
    });
    test("CSV supports CR line endings and no final newline", [&] {
        write(dir / "skins_catalogo.csv", "categoria,arma,nome,item_id\rarma,TEST WEAPON,Test skin,123\r"
              "arma,TEST WEAPON,Other skin,456");
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "CR-only CSV failed");
        require(catalog.entries[0].skins.size()==2, "CSV rows lost");
    });
    test("CSV keeps quoted commas newlines and escaped quotes", [&] {
        write(dir / "skins_catalogo.csv", header + "arma,TEST WEAPON,\"Test, \"\"skin\"\"\r\nsecond line\",123\r\n");
        skinchanger::Catalog catalog;
        require(skinchanger::load_catalog(catalog, dir.string()), "quoted CSV failed");
        require(catalog.entries[0].skins[0].name=="Test, \"skin\"\r\nsecond line", "quoted text changed");
    });
    // Minimal chunk streams exercise indexing independently of WIC decoding.
    std::string png("\x89PNG\r\n\x1a\n", 8);
    png.append("\0\0\0\x0d", 4); png += "IHDR";
    png.append("\0\0\0\x01\0\0\0\x01\x08\x06\0\0\0", 13);
    png.append(4, '\0'); png.append(4, '\0'); png += "IEND"; png.append(4, '\0');
    test("failed image reload preserves indexed data", [&] {
        write(dir / "images.bin", png);
        skinchanger::TextureCache cache;
        require(cache.index_png_blob((dir / "images.bin").string()), "index failed");
        write(dir / "images.bin", "bad");
        require(!cache.index_png_blob((dir / "images.bin").string()), "invalid blob accepted");
        require(cache.blob_count() == 1 && cache.blob_width(0) == 1,
                "previous image index lost or corrupt");
        cache.shutdown();
    });
    test("truncated trailing PNG is rejected", [&] {
        write(dir / "images.bin", png + png.substr(0, 20));
        skinchanger::TextureCache cache;
        require(!cache.index_png_blob((dir / "images.bin").string()), "partial blob accepted");
        cache.shutdown();
    });
    test("invalid PNG structure and dimensions preserve image index", [&] {
        skinchanger::TextureCache cache;
        require(cache.index_png_blob(png.data(),png.size()), "initial index failed");
        std::string no_header=png.substr(0,8)+png.substr(png.size()-12);
        require(!cache.index_png_blob(no_header.data(),no_header.size()), "PNG without IHDR accepted");
        auto zero_width=png;zero_width[19]=0;
        require(!cache.index_png_blob(zero_width.data(),zero_width.size()), "zero width accepted");
        auto overflow=png;overflow[16]='\x80';
        require(!cache.index_png_blob(overflow.data(),overflow.size()), "signed dimension overflow accepted");
        auto duplicate=png.substr(0,png.size()-12)+png.substr(8);
        require(!cache.index_png_blob(duplicate.data(),duplicate.size()), "duplicate IHDR accepted");
        require(cache.blob_count()==1 && cache.blob_width(0)==1, "old index lost");
    });
    if (argc == 2) test("shipped PNG catalog decodes and reloads", [&] {
        const auto path = (fs::path(argv[1]) / "assets/catalog.bin").string();
        ID3D11Device* device = nullptr;
        const HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
        require(SUCCEEDED(hr), "software graphics device failed");
        skinchanger::TextureCache cache;
        cache.init(device);
        const bool loaded = cache.index_png_blob(path);
        const bool decoded = loaded && cache.blob_count() >= 1538 && cache.blob_texture(0);
        const bool reloaded = cache.index_png_blob(path) && cache.blob_texture(0);
        const bool null_rejected = !cache.load_memory(nullptr, 8);
        ID3D11Device* second_device = nullptr;
        require(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,
            nullptr,0,D3D11_SDK_VERSION,&second_device,nullptr,nullptr)), "second device failed");
        cache.init(second_device);
        ID3D11Device* owner=nullptr;
        if(auto* texture=cache.blob_texture(0))texture->GetDevice(&owner);
        const bool switched=owner==second_device;
        if(owner)owner->Release();
        cache.shutdown();
        second_device->Release();
        device->Release();
        require(loaded && decoded && reloaded && null_rejected && switched,
                "shipped image load, decode, reload, device switch or null validation failed");
    });
    fs::remove_all(dir);
    return failures ? 1 : 0;
}
