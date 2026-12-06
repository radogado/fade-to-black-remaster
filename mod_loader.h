/*
 * Fade To Black Remaster — External Mod & HD Asset Override Loader
 * Supports:
 *   - Drop-in HD Textures: mods/textures/tex_<key>.png (.jpg, .tga)
 *   - One-click Texture Dumper: <savepath>/mods/dumped_textures/tex_<key>.png
 *   - Drop-in Soundtrack Overrides: mods/music/<track>.ogg or <track>.wav
 * Works on both Desktop and WebAssembly (IDBFS /saves/mods/).
 */

#ifndef MOD_LOADER_H__
#define MOD_LOADER_H__

#include <stdint.h>
#include <string>

struct ModMusicStream {
	virtual ~ModMusicStream() {}
	// Reads stereo interleaved int16 samples at targetSampleRate, looping seamlessly.
	// Volume is 0..127 and mixes additively into dst.
	virtual void mixSamples(int16_t *dst, int sampleCount, int volume127) = 0;
};

// Loads an RGBA8 override image for texKey from mods/textures/tex_<key>.(png|jpg|tga).
// Returns nullptr if no override exists. Free with modFreeTexturePixels().
uint8_t *modLoadTextureOverride(int16_t texKey, int *outW, int *outH);
void modFreeTexturePixels(uint8_t *pixels);

// Saves an RGBA8 texture dump to <savepath>/mods/dumped_textures/tex_<key>.png.
bool modDumpTexturePng(int16_t texKey, const uint32_t *rgbaPixels, int w, int h);

// Opens a looping OGG Vorbis or 16-bit PCM WAV override for trackName (e.g. "l1susp1.xmi")
// from mods/music/<stem>.(ogg|wav). Returns nullptr if no override exists.
ModMusicStream *modOpenMusicOverride(const char *trackName, int targetSampleRate);

// Returns human-readable directory path for dumped textures (e.g. ".../mods/dumped_textures").
std::string modGetDumpTexturesDir();

#endif // MOD_LOADER_H__
