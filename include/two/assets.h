// TwoDS - Assets (pixi.js Assets, synchronous: romfs is fast) and Spritesheet.
//   Assets::load<Texture>("bunny.png")          PNG / JPEG / BMP / TGA (stb_image) or .t3x (tex3ds)
//   Assets::load<Spritesheet>("sheet.json")     TexturePacker / pixi.js JSON (hash or array)
//   Assets::load<BitmapFont>("font.fnt")        BMFont text format
//   Assets::load<FontFace>("DejaVuSans.ttf")    TrueType for Text
// Paths are relative to Assets::basePath ("romfs:/" on the 3DS) unless they contain ':' or
// start with '/'. Loaded assets are cached by resolved path (and alias).
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "texture.h"

namespace two {

class BitmapFont;
class FontFace;

class Spritesheet {
public:
    TextureSource* source = nullptr;  // owned
    std::unordered_map<std::string, Texture*> textures;  // owned
    std::unordered_map<std::string, std::vector<Texture*>> animations;
    std::vector<std::string> frameOrder;  // frame names in file order
    std::string imagePath;

    // json = TexturePacker JSON; `image` = already loaded source (null: load meta.image from dir)
    static Spritesheet* parse(const std::string& json, const std::string& dir, TextureSource* image = nullptr);
    ~Spritesheet();
    Texture* get(const std::string& frame) const;
    const std::vector<Texture*>& animation(const std::string& name) const;
};

// Image decoding (stb_image): RGBA8 rows top-down.
bool decodeImage(const uint8_t* data, size_t size, std::vector<uint8_t>& rgba, int& w, int& h);
// Builds a TextureSource from a file's bytes (PNG & co, or t3x on the 3DS).
TextureSource* textureSourceFromFile(const std::string& path, const uint8_t* data, size_t size,
                                     const TextureSourceOptions& o);

class Assets {
public:
    static std::string basePath;
    static TextureSourceOptions textureOptions;  // defaults for loaded images

    template <class T>
    static T* load(const std::string& path);
    template <class T>
    static T* get(const std::string& key);
    // alias -> path (load<T>(alias) works afterwards)
    static void add(const std::string& alias, const std::string& src);
    static void unload(const std::string& key);
    static void unloadAll();
    static std::string resolve(const std::string& path);

    enum class Kind : uint8_t { Texture, Spritesheet, BitmapFont, FontFace };
    struct Entry {
        Kind kind;
        void* object;
    };
    static void* find(const std::string& key, Kind kind);
    static void store(const std::string& key, Kind kind, void* object);
};

template <> Texture* Assets::load<Texture>(const std::string& path);
template <> Spritesheet* Assets::load<Spritesheet>(const std::string& path);
template <> BitmapFont* Assets::load<BitmapFont>(const std::string& path);
template <> FontFace* Assets::load<FontFace>(const std::string& path);
template <> Texture* Assets::get<Texture>(const std::string& key);
template <> Spritesheet* Assets::get<Spritesheet>(const std::string& key);
template <> BitmapFont* Assets::get<BitmapFont>(const std::string& key);
template <> FontFace* Assets::get<FontFace>(const std::string& key);

}  // namespace two
