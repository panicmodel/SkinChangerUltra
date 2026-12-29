// language: C++, file: textures.cpp
// WIC-based PNG decode. No stb_image dependency: the shipped app links
// CoInitializeEx + CoCreateInstance and names "WIC factory" in its own strings,
// so WIC is the path it takes and the one that reproduces its output exactly.
#include "textures.h"

#include <cstring>
#include <limits>
#include <vector>

#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace skinchanger {
namespace {

// Shared WIC factory. Created once, kept for the process lifetime.
IWICImagingFactory* wic_factory() {
    static IWICImagingFactory* factory = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(&factory));
    }
    return factory;
}

// Validates the PNG signature and walks the chunk list to the end of IEND.
// Returns the total stream length, or 0 when the blob is not a PNG.
size_t png_stream_length(const uint8_t* data, size_t available) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (available < 8 || std::memcmp(data, sig, 8) != 0) return 0;

    size_t p = 8;
    bool header = false;
    while (available - p >= 12) {
        const uint32_t len = (uint32_t(data[p]) << 24) | (uint32_t(data[p + 1]) << 16) |
                             (uint32_t(data[p + 2]) << 8) | uint32_t(data[p + 3]);
        const uint8_t* type = data + p + 4;
        if (len > available - p - 12) return 0;
        const size_t next = p + 12 + len;
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (header || p != 8 || len != 13) return 0;
            for (size_t offset : {size_t(8), size_t(12)}) {
                const uint8_t* d = data + p + offset;
                const uint32_t dimension = (uint32_t(d[0]) << 24) | (uint32_t(d[1]) << 16) |
                    (uint32_t(d[2]) << 8) | uint32_t(d[3]);
                if (!dimension || dimension > static_cast<uint32_t>(std::numeric_limits<int>::max())) return 0;
            }
            header = true;
        } else if (!header) return 0;
        if (std::memcmp(type, "IEND", 4) == 0) return len == 0 ? next : 0;
        p = next;
    }
    return 0;
}

} // namespace

void TextureCache::init(ID3D11Device* device) {
    if (device_ != device) {
        for (auto*& texture : textures_) {
            if (texture) texture->Release();
            texture = nullptr;
        }
        decode_attempted_.assign(textures_.size(), false);
    }
    device_ = device;
}

void TextureCache::shutdown() {
    for (auto* t : textures_) if (t) t->Release();
    textures_.clear();
    decode_attempted_.clear();
    blob_.clear();
    png_offsets_.clear();
    png_sizes_.clear();
    device_ = nullptr;
}

ID3D11ShaderResourceView* TextureCache::decode(const uint8_t* data, size_t size) {
    IWICImagingFactory* factory = wic_factory();
    if (!factory || !device_ || !data || size == 0 ||
        size > std::numeric_limits<DWORD>::max()) return nullptr;

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream))) return nullptr;

    // WICStream::InitializeFromMemory takes a non-const pointer but never writes.
    if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))))
        return nullptr;

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr,
                                                WICDecodeMetadataCacheOnDemand, &decoder)))
        return nullptr;

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return nullptr;

    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter))) return nullptr;
    if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        return nullptr;

    UINT w = 0, h = 0;
    if (FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0) return nullptr;
    // Reject impossible GPU dimensions before allocating decoded pixels.
    if (w > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || h > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        return nullptr;

    const size_t stride = size_t(w) * 4;
    if (stride * h > std::numeric_limits<UINT>::max()) return nullptr;
    std::vector<uint8_t> pixels(stride * h);
    if (FAILED(converter->CopyPixels(nullptr, static_cast<UINT>(stride),
                                     static_cast<UINT>(pixels.size()), pixels.data())))
        return nullptr;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width            = w;
    desc.Height           = h;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sub{};
    sub.pSysMem     = pixels.data();
    sub.SysMemPitch = static_cast<UINT>(stride);

    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device_->CreateTexture2D(&desc, &sub, &texture))) return nullptr;

    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format                    = desc.Format;
    srv.ViewDimension             = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels       = 1;
    srv.Texture2D.MostDetailedMip = 0;

    ID3D11ShaderResourceView* view = nullptr;
    if (FAILED(device_->CreateShaderResourceView(texture.Get(), &srv, &view))) return nullptr;
    return view;
}

ID3D11ShaderResourceView* TextureCache::load_file(const std::string& path) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return nullptr; }
    std::vector<uint8_t> buf(static_cast<size_t>(n));
    const size_t got = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    if (got != buf.size()) return nullptr;
    return decode(buf.data(), buf.size());
}

ID3D11ShaderResourceView* TextureCache::load_memory(const void* data, size_t size) {
    return decode(static_cast<const uint8_t*>(data), size);
}

bool TextureCache::index_png_blob(const std::string& path) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return false; }

    std::vector<uint8_t> blob(static_cast<size_t>(n));
    const size_t got = fread(blob.data(), 1, blob.size(), f);
    fclose(f);
    if (got != blob.size()) return false;
    return index_png_blob(std::move(blob));
}

bool TextureCache::index_png_blob(const void* data, size_t size) {
    if (!data || !size) return false;
    const auto* bytes = static_cast<const uint8_t*>(data);
    return index_png_blob(std::vector<uint8_t>(bytes, bytes + size));
}

bool TextureCache::index_png_blob(std::vector<uint8_t> blob) {
    std::vector<size_t> offsets, sizes;
    size_t p = 0;
    while (p < blob.size()) {
        const size_t len = png_stream_length(blob.data() + p, blob.size() - p);
        if (len == 0) return false;
        offsets.push_back(p);
        sizes.push_back(len);
        p += len;
    }
    if (offsets.empty()) return false;
    std::vector<ID3D11ShaderResourceView*> textures(offsets.size(), nullptr);
    std::vector<bool> attempted(offsets.size(), false);
    for (auto* texture : textures_) if (texture) texture->Release();
    blob_.swap(blob);
    png_offsets_.swap(offsets);
    png_sizes_.swap(sizes);
    textures_.swap(textures);
    decode_attempted_.swap(attempted);
    return true;
}

ID3D11ShaderResourceView* TextureCache::blob_texture(size_t index) {
    if (index >= png_offsets_.size() || !device_) return nullptr;
    if (!decode_attempted_[index]) {
        decode_attempted_[index] = true;
        textures_[index] = decode(blob_.data() + png_offsets_[index], png_sizes_[index]);
    }
    return textures_[index];
}

int TextureCache::blob_width(size_t index) const {
    if (index >= png_offsets_.size()) return 0;
    const uint8_t* p = blob_.data() + png_offsets_[index];
    if (png_sizes_[index] < 24) return 0;
    return (int(p[16]) << 24) | (int(p[17]) << 16) | (int(p[18]) << 8) | int(p[19]);
}

int TextureCache::blob_height(size_t index) const {
    if (index >= png_offsets_.size()) return 0;
    const uint8_t* p = blob_.data() + png_offsets_[index];
    if (png_sizes_[index] < 24) return 0;
    return (int(p[20]) << 24) | (int(p[21]) << 16) | (int(p[22]) << 8) | int(p[23]);
}

} // namespace skinchanger
