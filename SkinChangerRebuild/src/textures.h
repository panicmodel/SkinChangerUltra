// language: C++, file: textures.h
// PNG -> ID3D11ShaderResourceView, decoded through WIC.
// The shipped build does exactly this: its string table carries "WIC factory",
// "decode PNG" and "DX11 texture" next to the CoInitializeEx import, and its
// tab table points at raw PNG bytes inside .rdata rather than at any icon font.
#pragma once
#include <string>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <d3d11.h>

namespace skinchanger {

class TextureCache {
public:
    TextureCache() = default;
    ~TextureCache() { shutdown(); }
    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    void init(ID3D11Device* device);
    void shutdown();

    // Decodes a PNG file from disk. Returns nullptr on failure.
    ID3D11ShaderResourceView* load_file(const std::string& path);

    // Decodes a PNG from a memory blob. Used for blobs embedded in binaries.
    ID3D11ShaderResourceView* load_memory(const void* data, size_t size);

    // Slices `count` PNGs out of a concatenated blob by scanning the PNG chunk
    // stream (the shipped catalog.bin / photos.bin are exactly that: 1538 and
    // 4714 back-to-back PNG streams with zero padding between them).
    bool index_png_blob(const std::string& path);
    bool index_png_blob(const void* data, size_t size);

    // Returns the texture for the i-th PNG in the last indexed blob, decoding
    // on first use. nullptr when the index or the decode fails.
    ID3D11ShaderResourceView* blob_texture(size_t index);

    size_t blob_count() const { return png_offsets_.size(); }
    int    blob_width(size_t index) const;
    int    blob_height(size_t index) const;

private:
    bool index_png_blob(std::vector<uint8_t> blob);
    ID3D11ShaderResourceView* decode(const uint8_t* data, size_t size);

    ID3D11Device* device_ = nullptr;
    std::vector<uint8_t>      blob_;
    std::vector<size_t>       png_offsets_;
    std::vector<size_t>       png_sizes_;
    std::vector<ID3D11ShaderResourceView*> textures_;
    std::vector<bool> decode_attempted_;
};

} // namespace skinchanger
