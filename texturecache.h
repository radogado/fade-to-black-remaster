/*
 * Fade To Black engine rewrite - Modern RGBA8 TextureCache (GL 3.3 Core / WebGL 2.0)
 */

#ifndef TEXTURECACHE_H__
#define TEXTURECACHE_H__

#include "gl_funcs.h"
#include "util.h"

struct Texture {
	GLuint id;
	int bitmapW, bitmapH;
	uint8_t *bitmapData;
	int texW, texH;
	float u, v;
	Texture *next;
	int16_t key;
	bool isModded;
};

struct TextureCache {

	TextureCache();
	~TextureCache();

	void init(const char *filter, const char *scaler);
	void flush();
	void setLinearFilter(bool linear);
	int dumpTexturesToMods();

	bool hasTexture(int16_t key) const;
	void releaseTexture(int16_t key);
	Texture *getCachedTexture(int16_t key, const uint8_t *data, int w, int h, bool rgb = false, const uint8_t *pal = 0);
	void convertTexture(const uint8_t *src, int w, int h, const uint32_t *clut, uint32_t *dst, int dstPitch);
	Texture *createTexture(const uint8_t *data, int w, int h, bool rgb = false, const uint8_t *pal = 0);
	void destroyTexture(Texture *);
	void updateTexture(Texture *, const uint8_t *data, int w, int h, bool rgb = false, const uint8_t *pal = 0);

	void convertPalette(const uint8_t *src, uint32_t *dst);
	void setPalette(const uint8_t *pal, bool updateTextures = true);

	int _filter;
	int _scaler;
	int _moddedCount;
	Texture *_texturesListHead, *_texturesListTail;
	uint32_t _clut[256];
	uint16_t *_texBuf16;
	uint16_t *_scaledBuf16;
};

#endif // TEXTURECACHE_H__
