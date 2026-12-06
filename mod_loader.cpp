/*
 * Fade To Black Remaster — External Mod & HD Asset Override Loader
 */

#include "mod_loader.h"
#include "file.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <filesystem>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "third_party/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb_image_write.h"

#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb_vorbis.c"

namespace fs = std::filesystem;

static std::vector<std::string> getModSearchDirs(const char *subDir) {
	std::vector<std::string> dirs;
	if (g_fileSavePath && g_fileSavePath[0]) {
		dirs.push_back(std::string(g_fileSavePath) + "/mods/" + subDir);
	}
	dirs.push_back(std::string("mods/") + subDir);
	dirs.push_back(std::string("../mods/") + subDir);
	return dirs;
}

static std::string findFileCaseInsensitive(const std::string &dir, const std::string &targetName) {
	std::error_code ec;
	if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
		return "";
	}
	for (const auto &entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
		if (!entry.is_regular_file(ec)) continue;
		const std::string fname = entry.path().filename().string();
		if (strcasecmp(fname.c_str(), targetName.c_str()) == 0) {
			return entry.path().string();
		}
	}
	return "";
}

uint8_t *modLoadTextureOverride(int16_t texKey, int *outW, int *outH) {
	if (texKey < 0) return nullptr;
	static const char *kExts[] = { "png", "jpg", "jpeg", "tga" };
	const auto dirs = getModSearchDirs("textures");
	char candidate[64];
	for (const std::string &dir : dirs) {
		for (int i = 0; i < ARRAYSIZE(kExts); ++i) {
			snprintf(candidate, sizeof(candidate), "tex_%d.%s", (int)texKey, kExts[i]);
			const std::string found = findFileCaseInsensitive(dir, candidate);
			if (!found.empty()) {
				int w = 0, h = 0, comp = 0;
				uint8_t *rgba = stbi_load(found.c_str(), &w, &h, &comp, 4);
				if (rgba && w > 0 && h > 0) {
					if (outW) *outW = w;
					if (outH) *outH = h;
					debug(kDebug_INFO, "Loaded HD texture override '%s' (%dx%d)", found.c_str(), w, h);
					return rgba;
				}
				if (rgba) stbi_image_free(rgba);
			}
		}
	}
	return nullptr;
}

void modFreeTexturePixels(uint8_t *pixels) {
	if (pixels) {
		stbi_image_free(pixels);
	}
}

std::string modGetDumpTexturesDir() {
	if (g_fileSavePath && g_fileSavePath[0]) {
		return std::string(g_fileSavePath) + "/mods/dumped_textures";
	}
	return "mods/dumped_textures";
}

bool modDumpTexturePng(int16_t texKey, const uint32_t *rgbaPixels, int w, int h) {
	if (texKey < 0 || !rgbaPixels || w <= 0 || h <= 0) {
		return false;
	}
	const std::string dir = modGetDumpTexturesDir();
	std::error_code ec;
	fs::create_directories(dir, ec);
	char filename[64];
	snprintf(filename, sizeof(filename), "tex_%d.png", (int)texKey);
	const std::string fullPath = dir + "/" + filename;
	return stbi_write_png(fullPath.c_str(), w, h, 4, rgbaPixels, w * 4) != 0;
}

static inline int16_t clampS16(int v) {
	if (v < -32768) return -32768;
	if (v > 32767) return 32767;
	return (int16_t)v;
}

// Generic decoded PCM stereo music stream with linear resampling & seamless loop
struct PcmModMusicStream : ModMusicStream {
	std::vector<int16_t> samples; // interleaved stereo (L, R)
	int srcRate = 22050;
	int dstRate = 22050;
	double framePos = 0.0;
	double step = 1.0;

	void initResampler(int sourceRate, int targetRate) {
		srcRate = sourceRate > 0 ? sourceRate : 22050;
		dstRate = targetRate > 0 ? targetRate : 22050;
		step = (double)srcRate / (double)dstRate;
		framePos = 0.0;
	}

	virtual void mixSamples(int16_t *dst, int sampleCount, int volume127) {
		const size_t totalFrames = samples.size() / 2;
		if (totalFrames == 0 || volume127 <= 0) {
			return;
		}
		for (int i = 0; i < sampleCount; i += 2) {
			size_t idx0 = (size_t)framePos;
			if (idx0 >= totalFrames) {
				framePos -= (double)totalFrames;
				idx0 = (size_t)framePos;
				if (idx0 >= totalFrames) {
					framePos = 0.0;
					idx0 = 0;
				}
			}
			const size_t idx1 = (idx0 + 1 < totalFrames) ? (idx0 + 1) : 0;
			const float frac = (float)(framePos - (double)idx0);
			const float l = samples[idx0 * 2 + 0] * (1.0f - frac) + samples[idx1 * 2 + 0] * frac;
			const float r = samples[idx0 * 2 + 1] * (1.0f - frac) + samples[idx1 * 2 + 1] * frac;
			dst[i + 0] = clampS16((int)dst[i + 0] + (int)(l * volume127 / 127.0f));
			dst[i + 1] = clampS16((int)dst[i + 1] + (int)(r * volume127 / 127.0f));
			framePos += step;
		}
	}
};

static ModMusicStream *loadWavMusic(const std::string &path, int targetRate) {
	FILE *fp = fopen(path.c_str(), "rb");
	if (!fp) return nullptr;
	uint8_t hdr[12];
	if (fread(hdr, 1, 12, fp) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
		fclose(fp);
		return nullptr;
	}
	int channels = 0, sampleRate = 0, bitsPerSample = 0, audioFormat = 0;
	std::vector<uint8_t> pcmBytes;
	uint8_t chHdr[8];
	while (fread(chHdr, 1, 8, fp) == 8) {
		const uint32_t sz = (uint32_t)chHdr[4] | ((uint32_t)chHdr[5] << 8) | ((uint32_t)chHdr[6] << 16) | ((uint32_t)chHdr[7] << 24);
		if (memcmp(chHdr, "fmt ", 4) == 0 && sz >= 16) {
			std::vector<uint8_t> fmt(sz);
			if (fread(fmt.data(), 1, sz, fp) != sz) break;
			audioFormat   = fmt[0] | (fmt[1] << 8);
			channels      = fmt[2] | (fmt[3] << 8);
			sampleRate    = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | (fmt[7] << 24);
			bitsPerSample = fmt[14] | (fmt[15] << 8);
		} else if (memcmp(chHdr, "data", 4) == 0 && sz > 0) {
			pcmBytes.resize(sz);
			if (fread(pcmBytes.data(), 1, sz, fp) != sz) {
				pcmBytes.clear();
			}
			break;
		} else {
			fseek(fp, (long)sz, SEEK_CUR);
		}
		if (sz & 1) fseek(fp, 1, SEEK_CUR);
	}
	fclose(fp);

	if (audioFormat != 1 || bitsPerSample != 16 || (channels != 1 && channels != 2) || pcmBytes.empty()) {
		return nullptr;
	}
	PcmModMusicStream *stream = new PcmModMusicStream();
	const size_t frames = pcmBytes.size() / (size_t)(channels * 2);
	stream->samples.resize(frames * 2);
	const int16_t *src = (const int16_t *)pcmBytes.data();
	if (channels == 2) {
		memcpy(stream->samples.data(), src, frames * 2 * sizeof(int16_t));
	} else {
		for (size_t i = 0; i < frames; ++i) {
			stream->samples[i * 2 + 0] = src[i];
			stream->samples[i * 2 + 1] = src[i];
		}
	}
	stream->initResampler(sampleRate, targetRate);
	debug(kDebug_INFO, "Loaded WAV music override '%s' (%d Hz, %d ch)", path.c_str(), sampleRate, channels);
	return stream;
}

static ModMusicStream *loadOggMusic(const std::string &path, int targetRate) {
	int channels = 0, sampleRate = 0;
	short *decoded = nullptr;
	const int frames = stb_vorbis_decode_filename(path.c_str(), &channels, &sampleRate, &decoded);
	if (frames <= 0 || !decoded || (channels != 1 && channels != 2)) {
		free(decoded);
		return nullptr;
	}
	PcmModMusicStream *stream = new PcmModMusicStream();
	stream->samples.resize((size_t)frames * 2);
	if (channels == 2) {
		memcpy(stream->samples.data(), decoded, (size_t)frames * 2 * sizeof(int16_t));
	} else {
		for (int i = 0; i < frames; ++i) {
			stream->samples[(size_t)i * 2 + 0] = decoded[i];
			stream->samples[(size_t)i * 2 + 1] = decoded[i];
		}
	}
	free(decoded);
	stream->initResampler(sampleRate, targetRate);
	debug(kDebug_INFO, "Loaded OGG music override '%s' (%d Hz, %d ch)", path.c_str(), sampleRate, channels);
	return stream;
}

ModMusicStream *modOpenMusicOverride(const char *trackName, int targetSampleRate) {
	if (!trackName || !trackName[0]) {
		return nullptr;
	}
	std::string stem(trackName);
	const size_t dot = stem.rfind('.');
	if (dot != std::string::npos) {
		stem = stem.substr(0, dot);
	}
	const auto dirs = getModSearchDirs("music");
	for (const std::string &dir : dirs) {
		const std::string ogg = findFileCaseInsensitive(dir, stem + ".ogg");
		if (!ogg.empty()) {
			if (ModMusicStream *s = loadOggMusic(ogg, targetSampleRate)) {
				return s;
			}
		}
		const std::string wav = findFileCaseInsensitive(dir, stem + ".wav");
		if (!wav.empty()) {
			if (ModMusicStream *s = loadWavMusic(wav, targetSampleRate)) {
				return s;
			}
		}
	}
	return nullptr;
}
