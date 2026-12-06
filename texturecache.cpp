/*
 * Fade To Black engine rewrite - Modern RGBA8 TextureCache (GL 3.3 Core / WebGL 2.0)
 */

#include "gl_funcs.h"
#include "mod_loader.h"
#include "scaler.h"
#include "texturecache.h"

static const int kLutTextureBufferSize = 320 * 200;

static inline uint32_t packRGBA8(int r, int g, int b, int a = 255) {
	return (uint32_t)(r & 0xFF)
		| ((uint32_t)(g & 0xFF) << 8)
		| ((uint32_t)(b & 0xFF) << 16)
		| ((uint32_t)(a & 0xFF) << 24);
}

static inline uint16_t packRGBA5551(int r, int g, int b, int a) {
	if (a == 0) return 0;
	return (uint16_t)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1);
}

static inline uint32_t unpackRGBA5551(uint16_t c) {
	if ((c & 1) == 0) return 0;
	const int r = ((c >> 11) & 31) * 255 / 31;
	const int g = ((c >> 6)  & 31) * 255 / 31;
	const int b = ((c >> 1)  & 31) * 255 / 31;
	return packRGBA8(r, g, b, 255);
}

static const struct {
	const char *name;
	int filter;
} _filters[] = {
	{ "nearest", GL_NEAREST },
	{ "linear", GL_LINEAR },
	{ 0, 0 },
};

static const struct {
	void (*proc)(uint16_t *dst, int dstPitch, const uint16_t *src, int srcPitch, int w, int h);
	const char *name;
	int factor;
} _scalers[] = {
	{ point1x, "point1x", 1 },
	{ point2x, "point2x", 2 },
	{ scale2x, "scale2x", 2 },
	{ point3x, "point3x", 3 },
	{ scale3x, "scale3x", 3 },
	{ 0, 0, 0 },
};

TextureCache::TextureCache()
	: _filter(GL_NEAREST), _scaler(0), _moddedCount(0),
	  _texturesListHead(0), _texturesListTail(0),
	  _texBuf16(0), _scaledBuf16(0) {
	memset(_clut, 0, sizeof(_clut));
}

TextureCache::~TextureCache() {
	free(_texBuf16);
	free(_scaledBuf16);
	flush();
}

void TextureCache::init(const char *filter, const char *scaler) {
	if (filter) {
		for (int i = 0; _filters[i].name; ++i) {
			if (strcasecmp(_filters[i].name, filter) == 0) {
				_filter = _filters[i].filter;
				break;
			}
		}
	}
	if (scaler) {
		for (int i = 0; _scalers[i].name; ++i) {
			if (strcasecmp(_scalers[i].name, scaler) == 0) {
				_scaler = i;
				break;
			}
		}
	}
	const int factor = _scalers[_scaler].factor;
	if (factor != 1) {
		_texBuf16 = (uint16_t *)malloc(kLutTextureBufferSize * sizeof(uint16_t));
		_scaledBuf16 = (uint16_t *)malloc(kLutTextureBufferSize * factor * factor * sizeof(uint16_t));
	}
}

void TextureCache::flush() {
	Texture *t = _texturesListHead;
	while (t) {
		Texture *next = t->next;
		glDeleteTextures(1, &t->id);
		free(t->bitmapData);
		delete t;
		t = next;
	}
	_texturesListHead = _texturesListTail = 0;
	_moddedCount = 0;
	memset(_clut, 0, sizeof(_clut));
}

void TextureCache::setLinearFilter(bool linear) {
	_filter = linear ? GL_LINEAR : GL_NEAREST;
	for (Texture *t = _texturesListHead; t; t = t->next) {
		if (t->key < 0 || t->isModded) {
			continue; // keep overlay and HD modded textures on their own filters
		}
		glBindTexture(GL_TEXTURE_2D, t->id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, _filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, _filter);
	}
}

int TextureCache::dumpTexturesToMods() {
	int dumped = 0;
	for (Texture *t = _texturesListHead; t; t = t->next) {
		if (t->key < 0 || !t->bitmapData || t->bitmapW <= 0 || t->bitmapH <= 0) {
			continue;
		}
		uint32_t *rgba = (uint32_t *)malloc((size_t)t->bitmapW * (size_t)t->bitmapH * sizeof(uint32_t));
		if (!rgba) continue;
		const uint8_t *src = t->bitmapData;
		for (int i = 0; i < t->bitmapW * t->bitmapH; ++i) {
			rgba[i] = _clut[src[i]];
		}
		if (modDumpTexturePng(t->key, rgba, t->bitmapW, t->bitmapH)) {
			++dumped;
		}
		free(rgba);
	}
	return dumped;
}

bool TextureCache::hasTexture(int16_t key) const {
	for (Texture *t = _texturesListHead; t; t = t->next) {
		if (t->key == key) {
			return true;
		}
	}
	return false;
}

void TextureCache::releaseTexture(int16_t key) {
	for (Texture *t = _texturesListHead; t; t = t->next) {
		if (t->key == key) {
			destroyTexture(t);
			break;
		}
	}
}

Texture *TextureCache::getCachedTexture(int16_t key, const uint8_t *data, int w, int h, bool rgb, const uint8_t *pal) {
	Texture *prev = 0;
	for (Texture *t = _texturesListHead; t; t = t->next) {
		if (t->key == key) {
			if (prev) { // move to head (LRU)
				prev->next = t->next;
				t->next = _texturesListHead;
				_texturesListHead = t;
				if (t == _texturesListTail) {
					_texturesListTail = prev;
				}
			}
			return t;
		}
		prev = t;
	}
	assert(data && w > 0 && h > 0);
	// Check for external HD PNG/JPG/TGA mod override first
	int modW = 0, modH = 0;
	if (uint8_t *modRgba = modLoadTextureOverride(key, &modW, &modH)) {
		Texture *t = new Texture;
		t->bitmapW = w;
		t->bitmapH = h;
		t->bitmapData = 0;
		t->texW = modW;
		t->texH = modH;
		t->u = 1.0f;
		t->v = 1.0f;
		t->key = key;
		t->isModded = true;
		t->next = 0;
		glGenTextures(1, &t->id);
		glBindTexture(GL_TEXTURE_2D, t->id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, modW, modH, 0, GL_RGBA, GL_UNSIGNED_BYTE, modRgba);
		modFreeTexturePixels(modRgba);
		if (!_texturesListHead) {
			_texturesListHead = _texturesListTail = t;
		} else {
			_texturesListTail->next = t;
			_texturesListTail = t;
		}
		++_moddedCount;
		return t;
	}
	Texture *t = createTexture(data, w, h, rgb, pal);
	if (t) {
		t->key = key;
	}
	return t;
}

void TextureCache::convertTexture(const uint8_t *src, int w, int h, const uint32_t *clut, uint32_t *dst, int dstPitch) {
	const int factor = _scalers[_scaler].factor;
	if (factor == 1 || (w * h > kLutTextureBufferSize)) {
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				dst[x] = clut[*src++];
			}
			dst += dstPitch;
		}
	} else {
		uint16_t clut16[256];
		for (int i = 0; i < 256; ++i) {
			const uint32_t c = clut[i];
			clut16[i] = packRGBA5551(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, (c >> 24) & 0xFF);
		}
		int offset = 0;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				_texBuf16[offset + x] = clut16[*src++];
			}
			offset += w;
		}
		const int sw = w * factor;
		const int sh = h * factor;
		_scalers[_scaler].proc(_scaledBuf16, sw, _texBuf16, w, w, h);
		for (int y = 0; y < sh; ++y) {
			const uint16_t *srcRow = _scaledBuf16 + y * sw;
			for (int x = 0; x < sw; ++x) {
				dst[x] = unpackRGBA5551(srcRow[x]);
			}
			dst += dstPitch;
		}
	}
}

Texture *TextureCache::createTexture(const uint8_t *data, int w, int h, bool rgb, const uint8_t *pal) {
	Texture *t = new Texture;
	t->bitmapW = w;
	t->bitmapH = h;
	if (rgb) {
		t->bitmapData = 0;
	} else {
		t->bitmapData = (uint8_t *)malloc(w * h);
		if (!t->bitmapData) {
			delete t;
			return 0;
		}
		memcpy(t->bitmapData, data, w * h);
		w *= _scalers[_scaler].factor;
		h *= _scalers[_scaler].factor;
	}
	// OpenGL 3.3 Core & WebGL 2.0 natively support non-power-of-two textures
	t->texW = w;
	t->texH = h;
	t->u = 1.0f;
	t->v = 1.0f;

	glGenTextures(1, &t->id);
	uint32_t *texData = (uint32_t *)calloc(t->texW * t->texH, sizeof(uint32_t));
	if (texData) {
		if (rgb) {
			uint32_t *p = texData;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					p[x] = packRGBA8(data[0], data[1], data[2], 255);
					data += 4;
				}
				p += t->texW;
			}
		} else if (pal) {
			uint32_t clut[256];
			convertPalette(pal, clut);
			convertTexture(t->bitmapData, t->bitmapW, t->bitmapH, clut, texData, t->texW);
		} else {
			convertTexture(t->bitmapData, t->bitmapW, t->bitmapH, _clut, texData, t->texW);
		}
		glBindTexture(GL_TEXTURE_2D, t->id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, _filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, _filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t->texW, t->texH, 0, GL_RGBA, GL_UNSIGNED_BYTE, texData);
		free(texData);
	}
	if (!_texturesListHead) {
		_texturesListHead = _texturesListTail = t;
	} else {
		_texturesListTail->next = t;
		_texturesListTail = t;
	}
	t->next = 0;
	t->key = -1;
	t->isModded = false;
	return t;
}

void TextureCache::destroyTexture(Texture *texture) {
	if (texture->isModded && _moddedCount > 0) {
		--_moddedCount;
	}
	glDeleteTextures(1, &texture->id);
	free(texture->bitmapData);
	if (texture == _texturesListHead) {
		_texturesListHead = texture->next;
		if (texture == _texturesListTail) {
			_texturesListTail = _texturesListHead;
		}
	} else {
		for (Texture *t = _texturesListHead; t; t = t->next) {
			if (t->next == texture) {
				t->next = texture->next;
				if (texture == _texturesListTail) {
					_texturesListTail = t;
				}
				break;
			}
		}
	}
	delete texture;
}

void TextureCache::updateTexture(Texture *t, const uint8_t *data, int w, int h, bool rgb, const uint8_t *pal) {
	assert(t->bitmapW == w && t->bitmapH == h);
	if (rgb) {
		assert(t->bitmapData == 0);
	} else {
		memcpy(t->bitmapData, data, w * h);
	}
	uint32_t *texData = (uint32_t *)calloc(t->texW * t->texH, sizeof(uint32_t));
	if (texData) {
		if (rgb) {
			uint32_t *p = texData;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					p[x] = packRGBA8(data[0], data[1], data[2], 255);
					data += 4;
				}
				p += t->texW;
			}
		} else {
			assert(pal);
			uint32_t clut[256];
			convertPalette(pal, clut);
			convertTexture(t->bitmapData, t->bitmapW, t->bitmapH, clut, texData, t->texW);
		}
		glBindTexture(GL_TEXTURE_2D, t->id);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t->texW, t->texH, GL_RGBA, GL_UNSIGNED_BYTE, texData);
		free(texData);
	}
}

void TextureCache::convertPalette(const uint8_t *src, uint32_t *dst) {
	const int r = *src++;
	const int g = *src++;
	const int b = *src++;
	if (r != 0 || g != 0 || b != 0) {
		dst[0] = packRGBA8(r, g, b, 255);
	} else {
		// Palette index 0 is transparent
		dst[0] = 0;
	}
	for (int i = 1; i < 256; ++i, src += 3) {
		dst[i] = packRGBA8(src[0], src[1], src[2], 255);
	}
}

void TextureCache::setPalette(const uint8_t *pal, bool updateTextures) {
	convertPalette(pal, _clut);
	if (updateTextures) {
		for (Texture *t = _texturesListHead; t; t = t->next) {
			if (!t->bitmapData) {
				continue;
			}
			uint32_t *texData = (uint32_t *)calloc(t->texW * t->texH, sizeof(uint32_t));
			if (texData) {
				convertTexture(t->bitmapData, t->bitmapW, t->bitmapH, _clut, texData, t->texW);
				glBindTexture(GL_TEXTURE_2D, t->id);
				glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t->texW, t->texH, GL_RGBA, GL_UNSIGNED_BYTE, texData);
				free(texData);
			}
		}
	}
}
