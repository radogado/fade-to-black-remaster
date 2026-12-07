/*
 * Fade To Black engine rewrite - Unified OpenGL 3.3 Core / WebGL 2.0 Renderer
 */

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "gl_funcs.h"
#include "render.h"
#include "texturecache.h"

static const int kOverlayWidth = 320;
static const int kOverlayHeight = 200;

static const float kFogColor[4] = { 0.08f, 0.09f, 0.11f, 1.0f };
static const float kLightDir[3] = { 0.15f, 0.85f, 0.50f };
static const float kPi = 3.14159265358979323846f;

struct Mat4 {
	float m[16]; // column-major (OpenGL convention)

	static Mat4 identity() {
		Mat4 r;
		memset(r.m, 0, sizeof(r.m));
		r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
		return r;
	}

	static Mat4 multiply(const Mat4 &a, const Mat4 &b) {
		Mat4 r;
		for (int col = 0; col < 4; ++col) {
			for (int row = 0; row < 4; ++row) {
				r.m[col * 4 + row] =
					a.m[0 * 4 + row] * b.m[col * 4 + 0] +
					a.m[1 * 4 + row] * b.m[col * 4 + 1] +
					a.m[2 * 4 + row] * b.m[col * 4 + 2] +
					a.m[3 * 4 + row] * b.m[col * 4 + 3];
			}
		}
		return r;
	}

	static Mat4 translate(float x, float y, float z) {
		Mat4 r = identity();
		r.m[12] = x;
		r.m[13] = y;
		r.m[14] = z;
		return r;
	}

	static Mat4 scale(float x, float y, float z) {
		Mat4 r = identity();
		r.m[0] = x;
		r.m[5] = y;
		r.m[10] = z;
		return r;
	}

	static Mat4 rotateY(float degrees) {
		const float rad = degrees * kPi / 180.0f;
		const float c = cosf(rad);
		const float s = sinf(rad);
		Mat4 r = identity();
		r.m[0] = c;
		r.m[2] = -s;
		r.m[8] = s;
		r.m[10] = c;
		return r;
	}

	static Mat4 ortho(float l, float r, float b, float t, float n, float f) {
		Mat4 res;
		memset(res.m, 0, sizeof(res.m));
		res.m[0] = 2.0f / (r - l);
		res.m[5] = 2.0f / (t - b);
		res.m[10] = -2.0f / (f - n);
		res.m[12] = -(r + l) / (r - l);
		res.m[13] = -(t + b) / (t - b);
		res.m[14] = -(f + n) / (f - n);
		res.m[15] = 1.0f;
		return res;
	}

	static Mat4 frustum(float l, float r, float b, float t, float n, float f) {
		Mat4 res;
		memset(res.m, 0, sizeof(res.m));
		res.m[0] = (2.0f * n) / (r - l);
		res.m[5] = (2.0f * n) / (t - b);
		res.m[8] = (r + l) / (r - l);
		res.m[9] = (t + b) / (t - b);
		res.m[10] = -(f + n) / (f - n);
		res.m[11] = -1.0f;
		res.m[14] = -(2.0f * f * n) / (f - n);
		return res;
	}

	bool operator==(const Mat4 &o) const {
		return memcmp(m, o.m, sizeof(m)) == 0;
	}

	bool operator!=(const Mat4 &o) const {
		return !(*this == o);
	}
};

struct GpuVertex {
	float x, y, z;
	float nx, ny, nz;
	float u, v;
	float r, g, b, a;
};

struct Vertex3f {
	float x, y, z;
};

static const char *kVertexShaderBody = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

uniform mat4 uProjection;
uniform mat4 uModelView;
uniform float uPointSize;

out vec2 vTexCoord;
out vec4 vColor;
out vec3 vNormalView;
out vec3 vViewPos;
out float vFogDepth;

void main() {
	vec4 viewPos = uModelView * vec4(aPos, 1.0);
	gl_Position = uProjection * viewPos;
	gl_PointSize = uPointSize;
	vTexCoord = aTexCoord;
	vColor = aColor;
	vNormalView = mat3(uModelView) * aNormal;
	vViewPos = viewPos.xyz;
	vFogDepth = length(viewPos.xyz);
}
)";

static const char *kFragmentShaderBody = R"(
in vec2 vTexCoord;
in vec4 vColor;
in vec3 vNormalView;
in vec3 vViewPos;
in float vFogDepth;

uniform sampler2D uTexture;
uniform int uUseTexture;
uniform int uUseLighting; // 0 = unlit, 1 = crisp faceted geometric normal, 2 = smooth vertex normal
uniform int uUseFog;
uniform int uAllowDynLights;
uniform vec3 uLightDir;
uniform vec4 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform int uDynLightCount;
uniform vec4 uDynLightPos[8];   // xyz = view-space position, w = radius
uniform vec3 uDynLightColor[8]; // rgb color intensity
uniform int uVideoFilter;       // 0 = normal, 2 = retro CRT scanlines
uniform float uOverlayTexHeight;

out vec4 FragColor;

void main() {
	vec4 baseColor = vColor;
	if (uUseTexture != 0) {
		baseColor *= texture(uTexture, vTexCoord);
	}
	if (baseColor.a < 0.004) {
		discard;
	}
	vec3 rgb = baseColor.rgb;
	if (uVideoFilter == 2) {
		// Authentic Retro CRT phosphor scanlines + subtle aperture vignette for .CIN cutscenes
		float scan = 0.84 + 0.16 * sin(vTexCoord.y * uOverlayTexHeight * 6.2831853);
		vec2 centered = vTexCoord * 2.0 - 1.0;
		float vig = clamp(1.0 - 0.18 * dot(centered, centered), 0.72, 1.0);
		rgb = clamp(rgb * (scan * vig * 1.08), 0.0, 1.0);
		FragColor = vec4(rgb, baseColor.a);
		return;
	}
	vec3 geomN = vec3(0.0, 1.0, 0.0);
	bool hasGeomN = false;
	if (uUseLighting == 1 || uAllowDynLights != 0) {
		vec3 dpdx = dFdx(vViewPos);
		vec3 dpdy = dFdy(vViewPos);
		vec3 faceN = cross(dpdx, dpdy);
		float fLen = length(faceN);
		if (fLen > 0.000001) {
			geomN = faceN / fLen;
			hasGeomN = true;
		}
	}
	if (uUseLighting == 1 && hasGeomN) {
		// Razor-sharp faceted vector shading from exact triangle geometry (zero 3-bit normal wobble)
		vec3 L = normalize(uLightDir);
		float ndl = abs(dot(geomN, L));
		float shade = 0.62 + 0.48 * ndl;
		rgb *= clamp(shade, 0.55, 1.12);
	} else if (uUseLighting == 2) {
		float nLen = length(vNormalView);
		if (nLen > 0.0001) {
			vec3 N = vNormalView / nLen;
			vec3 L = normalize(uLightDir);
			float ndl = abs(dot(N, L));
			float diffuse = 0.48 + 0.60 * ndl;
			rgb *= clamp(diffuse, 0.42, 1.12);
		}
	} else if (uUseTexture != 0 && uAllowDynLights != 0 && hasGeomN) {
		// Subtle architectural directional shading on textured walls/floors for crisp 3D depth
		vec3 L = normalize(uLightDir);
		float ndl = abs(dot(geomN, L));
		rgb *= (0.86 + 0.18 * ndl);
	}
	if (uAllowDynLights != 0 && uDynLightCount > 0) {
		for (int i = 0; i < 8; ++i) {
			if (i >= uDynLightCount) break;
			vec3 toL = uDynLightPos[i].xyz - vViewPos;
			float distSq = dot(toL, toL);
			float rad = uDynLightPos[i].w;
			float atten = clamp(1.0 - distSq / max(rad * rad, 0.001), 0.0, 1.0);
			atten *= atten;
			if (atten > 0.001) {
				float facing = hasGeomN ? (0.45 + 0.55 * abs(dot(geomN, normalize(toL)))) : 1.0;
				rgb += (baseColor.rgb * 0.75 + vec3(0.25)) * uDynLightColor[i] * (atten * facing);
			}
		}
	}
	if (uUseFog != 0) {
		float fogFactor = clamp((uFogEnd - vFogDepth) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);
		rgb = mix(uFogColor.rgb, rgb, fogFactor);
	}
	FragColor = vec4(rgb, baseColor.a);
}
)";

struct DrawCmd {
	size_t firstVert;
	size_t vertCount;
	GLenum mode;
	bool useTex;
	GLuint texId;
	int lightMode;
	bool useFog;
	bool allowDynLights;
	bool ignoreDepth;
	int videoFilter;
	float overlayTexHeight;
	float pointSize;
	Mat4 projection;
	Mat4 modelView;
};

struct GLState {
	static const int kVboRingCount = 3;
	GLuint program = 0;
	GLuint vaos[kVboRingCount] = { 0, 0, 0 };
	GLuint vbos[kVboRingCount] = { 0, 0, 0 };
	size_t vboCapacities[kVboRingCount] = { 0, 0, 0 };
	int vboRingIdx = 0;

	GLint locProjection = -1;
	GLint locModelView = -1;
	GLint locPointSize = -1;
	GLint locTexture = -1;
	GLint locUseTexture = -1;
	GLint locUseLighting = -1;
	GLint locUseFog = -1;
	GLint locAllowDynLights = -1;
	GLint locLightDir = -1;
	GLint locFogColor = -1;
	GLint locFogStart = -1;
	GLint locFogEnd = -1;
	GLint locDynLightCount = -1;
	GLint locDynLightPos = -1;
	GLint locDynLightColor = -1;
	GLint locVideoFilter = -1;
	GLint locOverlayTexHeight = -1;

	static const int kMaxDynLights = 8;
	int dynLightCount = 0;
	float dynLightWorldPos[kMaxDynLights * 4];  // x, y, z, radius
	float dynLightColor[kMaxDynLights * 3];     // r, g, b
	float dynLightViewPos[kMaxDynLights * 4];
	bool dynLightsUploaded = false;

	Mat4 projection = Mat4::identity();
	Mat4 viewMatrix = Mat4::identity();
	Mat4 modelView = Mat4::identity();
	Mat4 savedModelView = Mat4::identity();
	bool inObjectDraw = false;

	bool projFogAllowed = false;
	bool projLightingAllowed = false;
	bool projDynLightsAllowed = false;
	bool ignoreDepth = false;
	int curVideoFilter = 0;
	float curOverlayTexHeight = 200.0f;
	float curColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	std::vector<GpuVertex> scratchVerts;
	std::vector<GpuVertex> frameVerts;
	std::vector<DrawCmd> drawCmds;

	static GLuint compileShader(GLenum type, const char *body) {
#ifdef F2B_GL_ES3
		const char *header = "#version 300 es\nprecision highp float;\n";
#else
		const char *header = "#version 330 core\n";
#endif
		const char *sources[2] = { header, body };
		GLuint sh = glCreateShader(type);
		glShaderSource(sh, 2, sources, nullptr);
		glCompileShader(sh);
		GLint ok = 0;
		glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
		if (!ok) {
			char log[1024];
			glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
			fprintf(stderr, "Shader compile error (%s):\n%s\n", type == GL_VERTEX_SHADER ? "VS" : "FS", log);
		}
		return sh;
	}

	void init() {
		GLuint vs = compileShader(GL_VERTEX_SHADER, kVertexShaderBody);
		GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFragmentShaderBody);
		program = glCreateProgram();
		glAttachShader(program, vs);
		glAttachShader(program, fs);
		glLinkProgram(program);
		GLint ok = 0;
		glGetProgramiv(program, GL_LINK_STATUS, &ok);
		if (!ok) {
			char log[1024];
			glGetProgramInfoLog(program, sizeof(log), nullptr, log);
			fprintf(stderr, "Shader link error:\n%s\n", log);
		}
		glDeleteShader(vs);
		glDeleteShader(fs);

		locProjection  = glGetUniformLocation(program, "uProjection");
		locModelView   = glGetUniformLocation(program, "uModelView");
		locPointSize   = glGetUniformLocation(program, "uPointSize");
		locTexture     = glGetUniformLocation(program, "uTexture");
		locUseTexture  = glGetUniformLocation(program, "uUseTexture");
		locUseLighting   = glGetUniformLocation(program, "uUseLighting");
		locUseFog        = glGetUniformLocation(program, "uUseFog");
		locAllowDynLights = glGetUniformLocation(program, "uAllowDynLights");
		locLightDir      = glGetUniformLocation(program, "uLightDir");
		locFogColor      = glGetUniformLocation(program, "uFogColor");
		locFogStart      = glGetUniformLocation(program, "uFogStart");
		locFogEnd        = glGetUniformLocation(program, "uFogEnd");
		locDynLightCount = glGetUniformLocation(program, "uDynLightCount");
		locDynLightPos   = glGetUniformLocation(program, "uDynLightPos");
		locDynLightColor = glGetUniformLocation(program, "uDynLightColor");
		locVideoFilter      = glGetUniformLocation(program, "uVideoFilter");
		locOverlayTexHeight = glGetUniformLocation(program, "uOverlayTexHeight");

		const GLsizei stride = (GLsizei)sizeof(GpuVertex);
		glGenVertexArrays(kVboRingCount, vaos);
		glGenBuffers(kVboRingCount, vbos);
		for (int i = 0; i < kVboRingCount; ++i) {
			glBindVertexArray(vaos[i]);
			glBindBuffer(GL_ARRAY_BUFFER, vbos[i]);
			vboCapacities[i] = 16384;
			glBufferData(GL_ARRAY_BUFFER, vboCapacities[i] * sizeof(GpuVertex), nullptr, GL_STREAM_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void *)0);
			glEnableVertexAttribArray(1);
			glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(3 * sizeof(float)));
			glEnableVertexAttribArray(2);
			glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void *)(6 * sizeof(float)));
			glEnableVertexAttribArray(3);
			glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (const void *)(8 * sizeof(float)));
		}
		vboRingIdx = 0;
		frameVerts.reserve(16384);
		drawCmds.reserve(512);

		glUseProgram(program);
		glUniform1i(locTexture, 0);
		glUniform3fv(locLightDir, 1, kLightDir);
		glUniform4fv(locFogColor, 1, kFogColor);
		glUniform1f(locFogStart, 24.0f);
		glUniform1f(locFogEnd, 320.0f);
		glUniform1f(locPointSize, 1.0f);
		glUniform1i(locVideoFilter, 0);
		glUniform1f(locOverlayTexHeight, 200.0f);
	}

	void shutdown() {
		frameVerts.clear();
		drawCmds.clear();
		for (int i = 0; i < kVboRingCount; ++i) {
			if (vbos[i]) { glDeleteBuffers(1, &vbos[i]); vbos[i] = 0; }
			if (vaos[i]) { glDeleteVertexArrays(1, &vaos[i]); vaos[i] = 0; }
			vboCapacities[i] = 0;
		}
		if (program) { glDeleteProgram(program); program = 0; }
	}

	void setColor4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
		curColor[0] = r / 255.0f;
		curColor[1] = g / 255.0f;
		curColor[2] = b / 255.0f;
		curColor[3] = a / 255.0f;
	}

	void uploadDynamicLightsForView() {
		if (dynLightCount <= 0) {
			glUniform1i(locDynLightCount, 0);
			dynLightsUploaded = true;
			return;
		}
		for (int i = 0; i < dynLightCount; ++i) {
			const float wx = dynLightWorldPos[i * 4 + 0];
			const float wy = dynLightWorldPos[i * 4 + 1];
			const float wz = dynLightWorldPos[i * 4 + 2];
			const float rad = dynLightWorldPos[i * 4 + 3];
			dynLightViewPos[i * 4 + 0] = viewMatrix.m[0] * wx + viewMatrix.m[4] * wy + viewMatrix.m[8]  * wz + viewMatrix.m[12];
			dynLightViewPos[i * 4 + 1] = viewMatrix.m[1] * wx + viewMatrix.m[5] * wy + viewMatrix.m[9]  * wz + viewMatrix.m[13];
			dynLightViewPos[i * 4 + 2] = viewMatrix.m[2] * wx + viewMatrix.m[6] * wy + viewMatrix.m[10] * wz + viewMatrix.m[14];
			dynLightViewPos[i * 4 + 3] = rad;
		}
		glUniform1i(locDynLightCount, dynLightCount);
		glUniform4fv(locDynLightPos, dynLightCount, dynLightViewPos);
		glUniform3fv(locDynLightColor, dynLightCount, dynLightColor);
		dynLightsUploaded = true;
	}

	void drawPrimitives(GLenum mode, const GpuVertex *verts, size_t count, bool useTex, GLuint texId, int lightMode, bool useFog, float pointSize = 1.0f) {
		if (count == 0) return;

		const size_t firstVert = frameVerts.size();
		frameVerts.insert(frameVerts.end(), verts, verts + count);

		if (!drawCmds.empty()) {
			DrawCmd &last = drawCmds.back();
			if (last.mode == mode &&
			    last.useTex == useTex &&
			    (!useTex || last.texId == texId) &&
			    last.lightMode == lightMode &&
			    last.useFog == useFog &&
			    last.allowDynLights == projDynLightsAllowed &&
			    last.ignoreDepth == ignoreDepth &&
			    last.videoFilter == curVideoFilter &&
			    (curVideoFilter == 0 || last.overlayTexHeight == curOverlayTexHeight) &&
			    (mode != GL_POINTS || last.pointSize == pointSize) &&
			    last.projection == projection &&
			    last.modelView == modelView) {
				last.vertCount += count;
				return;
			}
		}

		DrawCmd cmd;
		cmd.firstVert = firstVert;
		cmd.vertCount = count;
		cmd.mode = mode;
		cmd.useTex = useTex;
		cmd.texId = useTex ? texId : 0;
		cmd.lightMode = lightMode;
		cmd.useFog = useFog;
		cmd.allowDynLights = projDynLightsAllowed;
		cmd.ignoreDepth = ignoreDepth;
		cmd.videoFilter = curVideoFilter;
		cmd.overlayTexHeight = curOverlayTexHeight;
		cmd.pointSize = pointSize;
		cmd.projection = projection;
		cmd.modelView = modelView;
		drawCmds.push_back(cmd);
	}

	void flushFrame() {
		if (drawCmds.empty() || frameVerts.empty()) {
			frameVerts.clear();
			drawCmds.clear();
			return;
		}

		const int ring = vboRingIdx;
		vboRingIdx = (vboRingIdx + 1) % kVboRingCount;

		glUseProgram(program);
		glBindVertexArray(vaos[ring]);
		glBindBuffer(GL_ARRAY_BUFFER, vbos[ring]);

		const size_t totalVerts = frameVerts.size();
		if (totalVerts > vboCapacities[ring]) {
			while (vboCapacities[ring] < totalVerts) {
				vboCapacities[ring] = vboCapacities[ring] ? vboCapacities[ring] * 2 : 16384;
			}
		}
		// Single orphan + upload for the entire batch (avoids GL-on-Metal per-draw VBO stalls)
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vboCapacities[ring] * sizeof(GpuVertex)), nullptr, GL_STREAM_DRAW);
		glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(totalVerts * sizeof(GpuVertex)), frameVerts.data());

		bool hasProj = false;
		bool hasMV = false;
		Mat4 curProj;
		Mat4 curMV;
		int curUseTex = -1;
		GLuint curTexId = 0;
		int curLightMode = -1;
		int curUseFog = -1;
		int curAllowDyn = -1;
		int curVidFilter = -1;
		float curOvlH = -1.0f;
		float curPtSize = -1.0f;
		int curDepthIgnore = -1;

		glActiveTexture(GL_TEXTURE0);

		for (size_t i = 0; i < drawCmds.size(); ++i) {
			const DrawCmd &cmd = drawCmds[i];
			const int dIgnore = cmd.ignoreDepth ? 1 : 0;
			if (dIgnore != curDepthIgnore) {
				if (cmd.ignoreDepth) {
					glDisable(GL_DEPTH_TEST);
				} else {
					glEnable(GL_DEPTH_TEST);
				}
				curDepthIgnore = dIgnore;
			}
			if (!hasProj || cmd.projection != curProj) {
				glUniformMatrix4fv(locProjection, 1, GL_FALSE, cmd.projection.m);
				curProj = cmd.projection;
				hasProj = true;
			}
			if (!hasMV || cmd.modelView != curMV) {
				glUniformMatrix4fv(locModelView, 1, GL_FALSE, cmd.modelView.m);
				curMV = cmd.modelView;
				hasMV = true;
			}
			if (cmd.pointSize != curPtSize) {
				glUniform1f(locPointSize, cmd.pointSize);
				curPtSize = cmd.pointSize;
			}
			const int uTex = cmd.useTex ? 1 : 0;
			if (uTex != curUseTex) {
				glUniform1i(locUseTexture, uTex);
				curUseTex = uTex;
			}
			if (cmd.lightMode != curLightMode) {
				glUniform1i(locUseLighting, cmd.lightMode);
				curLightMode = cmd.lightMode;
			}
			const int uFog = cmd.useFog ? 1 : 0;
			if (uFog != curUseFog) {
				glUniform1i(locUseFog, uFog);
				curUseFog = uFog;
			}
			const int uDyn = cmd.allowDynLights ? 1 : 0;
			if (uDyn != curAllowDyn) {
				glUniform1i(locAllowDynLights, uDyn);
				curAllowDyn = uDyn;
			}
			if (cmd.allowDynLights && !dynLightsUploaded) {
				uploadDynamicLightsForView();
			}
			if (cmd.videoFilter != curVidFilter) {
				glUniform1i(locVideoFilter, cmd.videoFilter);
				curVidFilter = cmd.videoFilter;
			}
			if (cmd.videoFilter != 0 && cmd.overlayTexHeight != curOvlH) {
				glUniform1f(locOverlayTexHeight, cmd.overlayTexHeight);
				curOvlH = cmd.overlayTexHeight;
			}
			if (cmd.useTex && cmd.texId != curTexId) {
				glBindTexture(GL_TEXTURE_2D, cmd.texId);
				curTexId = cmd.texId;
			}
			glDrawArrays(cmd.mode, (GLint)cmd.firstVert, (GLsizei)cmd.vertCount);
		}

		// Sync GL_DEPTH_TEST back to current logical state
		if ((ignoreDepth ? 1 : 0) != curDepthIgnore) {
			if (ignoreDepth) {
				glDisable(GL_DEPTH_TEST);
			} else {
				glEnable(GL_DEPTH_TEST);
			}
		}

		frameVerts.clear();
		drawCmds.clear();
	}
};

static TextureCache _textureCache;
static GLState _gl;
static Vertex3f _cameraPos;
static float _cameraPitch;
static uint64_t _frameTimeStampMs = 0;
static float _screenAspect = 4.0f / 3.0f;

static GpuVertex makeVert(float x, float y, float z, float nx, float ny, float nz, float u, float v) {
	GpuVertex gv;
	gv.x = x; gv.y = y; gv.z = z;
	gv.nx = nx; gv.ny = ny; gv.nz = nz;
	gv.u = u; gv.v = v;
	gv.r = _gl.curColor[0];
	gv.g = _gl.curColor[1];
	gv.b = _gl.curColor[2];
	gv.a = _gl.curColor[3];
	return gv;
}

static void emitQuad2i(int x, int y, int w, int h, bool useFog) {
	const float x0 = (float)x, y0 = (float)y;
	const float x1 = (float)(x + w), y1 = (float)(y + h);
	GpuVertex v[6] = {
		makeVert(x0, y0, 0, 0, 0, 1, 0, 0),
		makeVert(x1, y0, 0, 0, 0, 1, 0, 0),
		makeVert(x1, y1, 0, 0, 0, 1, 0, 0),
		makeVert(x0, y0, 0, 0, 0, 1, 0, 0),
		makeVert(x1, y1, 0, 0, 0, 1, 0, 0),
		makeVert(x0, y1, 0, 0, 0, 1, 0, 0)
	};
	_gl.drawPrimitives(GL_TRIANGLES, v, 6, false, 0, false, useFog);
}

static void emitQuadTex2i(int x, int y, int w, int h, const float *uv, GLuint texId, bool useFog) {
	const float x0 = (float)x, y0 = (float)y;
	const float x1 = (float)(x + w), y1 = (float)(y + h);
	GpuVertex v[6] = {
		makeVert(x0, y0, 0, 0, 0, 1, uv[0], uv[1]),
		makeVert(x1, y0, 0, 0, 0, 1, uv[2], uv[3]),
		makeVert(x1, y1, 0, 0, 0, 1, uv[4], uv[5]),
		makeVert(x0, y0, 0, 0, 0, 1, uv[0], uv[1]),
		makeVert(x1, y1, 0, 0, 0, 1, uv[4], uv[5]),
		makeVert(x0, y1, 0, 0, 0, 1, uv[6], uv[7])
	};
	_gl.drawPrimitives(GL_TRIANGLES, v, 6, true, texId, false, useFog);
}

static void emitQuadTex3i(const Vertex *vertices, const float *uv, GLuint texId, bool useFog) {
	GpuVertex v[6] = {
		makeVert((float)vertices[0].x, (float)vertices[0].y, (float)vertices[0].z, 0, 0, 0, uv[0], uv[1]),
		makeVert((float)vertices[1].x, (float)vertices[1].y, (float)vertices[1].z, 0, 0, 0, uv[2], uv[3]),
		makeVert((float)vertices[2].x, (float)vertices[2].y, (float)vertices[2].z, 0, 0, 0, uv[4], uv[5]),
		makeVert((float)vertices[0].x, (float)vertices[0].y, (float)vertices[0].z, 0, 0, 0, uv[0], uv[1]),
		makeVert((float)vertices[2].x, (float)vertices[2].y, (float)vertices[2].z, 0, 0, 0, uv[4], uv[5]),
		makeVert((float)vertices[3].x, (float)vertices[3].y, (float)vertices[3].z, 0, 0, 0, uv[6], uv[7])
	};
	_gl.drawPrimitives(GL_TRIANGLES, v, 6, true, texId, false, useFog);
}

static void emitTriTex3i(const Vertex *vertices, const float *uv, GLuint texId, bool useFog) {
	GpuVertex v[3] = {
		makeVert((float)vertices[0].x, (float)vertices[0].y, (float)vertices[0].z, 0, 0, 0, uv[0], uv[1]),
		makeVert((float)vertices[1].x, (float)vertices[1].y, (float)vertices[1].z, 0, 0, 0, uv[2], uv[3]),
		makeVert((float)vertices[2].x, (float)vertices[2].y, (float)vertices[2].z, 0, 0, 0, uv[4], uv[5])
	};
	_gl.drawPrimitives(GL_TRIANGLES, v, 3, true, texId, false, useFog);
}

static void emitTriFan3i(const Vertex *vertices, int count, int lightMode, bool useFog) {
	if (count < 3) return;
	_gl.scratchVerts.clear();
	const int triCount = count - 2;
	_gl.scratchVerts.reserve((size_t)triCount * 3);
	const GpuVertex v0 = makeVert(
		(float)vertices[0].x, (float)vertices[0].y, (float)vertices[0].z,
		(float)vertices[0].nx, (float)vertices[0].ny, (float)vertices[0].nz, 0, 0);
	for (int i = 1; i < count - 1; ++i) {
		_gl.scratchVerts.push_back(v0);
		_gl.scratchVerts.push_back(makeVert(
			(float)vertices[i].x, (float)vertices[i].y, (float)vertices[i].z,
			(float)vertices[i].nx, (float)vertices[i].ny, (float)vertices[i].nz, 0, 0));
		_gl.scratchVerts.push_back(makeVert(
			(float)vertices[i + 1].x, (float)vertices[i + 1].y, (float)vertices[i + 1].z,
			(float)vertices[i + 1].nx, (float)vertices[i + 1].ny, (float)vertices[i + 1].nz, 0, 0));
	}
	_gl.drawPrimitives(GL_TRIANGLES, _gl.scratchVerts.data(), _gl.scratchVerts.size(), false, 0, lightMode, useFog);
}

static void emitTriFan3f(const float *xyz, int count, int lightMode, bool useFog) {
	if (count < 3) return;
	_gl.scratchVerts.clear();
	const int triCount = count - 2;
	_gl.scratchVerts.reserve((size_t)triCount * 3);
	const GpuVertex v0 = makeVert(xyz[0], xyz[1], xyz[2], 0, 0, 0, 0, 0);
	for (int i = 1; i < count - 1; ++i) {
		_gl.scratchVerts.push_back(v0);
		_gl.scratchVerts.push_back(makeVert(xyz[i * 3 + 0], xyz[i * 3 + 1], xyz[i * 3 + 2], 0, 0, 0, 0, 0));
		_gl.scratchVerts.push_back(makeVert(xyz[(i + 1) * 3 + 0], xyz[(i + 1) * 3 + 1], xyz[(i + 1) * 3 + 2], 0, 0, 0, 0, 0));
	}
	_gl.drawPrimitives(GL_TRIANGLES, _gl.scratchVerts.data(), _gl.scratchVerts.size(), false, 0, lightMode, useFog);
}

static void emitPoint3i(const Vertex *pos, bool useFog) {
	GpuVertex v = makeVert((float)pos->x, (float)pos->y, (float)pos->z, 0, 0, 0, 0, 0);
	_gl.drawPrimitives(GL_POINTS, &v, 1, false, 0, false, useFog, 4.0f);
}

Render::Render(const RenderParams *params) {
	memset(_clut, 0, sizeof(_clut));
	_w = 640;
	_h = 480;
	_aspectRatio = 1.0f;
	_fov = 0.0f;
	_screenshotBuf = 0;
	memset(&_overlay, 0, sizeof(_overlay));
	_overlay.r = _overlay.g = _overlay.b = 255;
	_viewport.changed = true;
	_viewport.wScale = 256;
	_viewport.hScale = 256;
	_textureCache.init(params->textureFilter, params->textureScaler);
	_paletteGreyScale = false;
	_paletteRgbScale = 256;
	_fog = params->fog;
	_lighting = params->gouraud;
	_shadingMode = params->gouraud ? 1 : 0; // Default: crisp faceted vector shading
	_videoFilter = 1; // Default: smooth bilinear for .CIN cutscenes (0=Crisp, 1=Bilinear, 2=Retro CRT)
	_linearTextures = (_textureCache._filter == GL_LINEAR);
	_drawObjectIgnoreDepth = false;
	_frameTimeStampMs = SDL_GetTicks64();
	_framesCount = 0;
	_framesPerSec = 0;

	_gl.init();

	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_DEPTH_TEST);
#ifndef F2B_GL_ES3
	glEnable(GL_PROGRAM_POINT_SIZE);
	glEnable(GL_MULTISAMPLE);
#endif
}

Render::~Render() {
	_gl.shutdown();
	free(_screenshotBuf);
}

void Render::flushCachedTextures() {
	_gl.flushFrame();
	_textureCache.flush();
	_overlay.tex = 0;
}

void Render::resizeScreen(int w, int h, float *p, int fov) {
	_w = w > 0 ? w : 640;
	_h = h > 0 ? h : 480;
	_screenAspect = (float)_w / (float)_h;
	_aspectRatio = (p && p[3] != 0.0f) ? (p[2] / p[3]) : 1.0f;
	if (fov > 0) {
		_fov = fov / 360.0f;
	}
	_viewport.x = 0;
	_viewport.y = 0;
	_viewport.w = _w;
	_viewport.h = _h;
	_viewport.changed = true;
	free(_screenshotBuf);
	_screenshotBuf = 0;
}

void Render::setCameraPos(int x, int y, int z, int shift) {
	const float div = (float)(1 << shift);
	setCameraPosF(x / div, y / div, z / div);
}

void Render::setCameraPitch(int ry) {
	setCameraPitchF(ry * 360.0f / 1024.0f);
}

void Render::setCameraPosF(float x, float y, float z) {
	_cameraPos.x = x;
	_cameraPos.y = y;
	_cameraPos.z = z;
}

void Render::setCameraPitchF(float yawDegrees) {
	_cameraPitch = yawDegrees;
}

void Render::clearDynamicLights() {
	if (!_gl.drawCmds.empty()) {
		_gl.flushFrame();
	}
	_gl.dynLightCount = 0;
	_gl.dynLightsUploaded = false;
}

void Render::addDynamicLight(float x, float y, float z, float r, float g, float b, float radius) {
	if (_gl.dynLightCount >= GLState::kMaxDynLights) {
		return;
	}
	if (!_gl.drawCmds.empty()) {
		_gl.flushFrame();
	}
	const int idx = _gl.dynLightCount++;
	_gl.dynLightWorldPos[idx * 4 + 0] = x;
	_gl.dynLightWorldPos[idx * 4 + 1] = y;
	_gl.dynLightWorldPos[idx * 4 + 2] = z;
	_gl.dynLightWorldPos[idx * 4 + 3] = radius;
	_gl.dynLightColor[idx * 3 + 0] = r;
	_gl.dynLightColor[idx * 3 + 1] = g;
	_gl.dynLightColor[idx * 3 + 2] = b;
	_gl.dynLightsUploaded = false;
}

void Render::adjustFov(int deltaDeg) {
	int cur = (_fov > 0.0f) ? (int)lroundf(_fov * 360.0f) : 90;
	setFovDeg(cur + deltaDeg);
}

void Render::setFovDeg(int deg) {
	const int cur = CLIP(deg, 65, 120);
	_fov = cur / 360.0f;
	debug(kDebug_INFO, "FOV set to %d deg", cur);
}

int Render::getFovDeg() const {
	return (_fov > 0.0f) ? (int)lroundf(_fov * 360.0f) : 90;
}

bool Render::hasTexture(int16_t key) {
	return _textureCache.hasTexture(key);
}

void Render::prepareTextureLut(const uint8_t *data, int w, int h, const uint8_t *clut, int16_t texKey) {
	_textureCache.getCachedTexture(texKey, data, w, h, false, clut);
}

void Render::prepareTextureRgb(const uint8_t *data, int w, int h, int16_t texKey) {
	_textureCache.getCachedTexture(texKey, data, w, h, true);
}

void Render::releaseTexture(int16_t texKey) {
	_gl.flushFrame();
	_textureCache.releaseTexture(texKey);
}

void Render::toggleGouraudShading() {
	setShadingMode((_shadingMode + 1) % 3);
}

void Render::setShadingMode(int mode) {
	_shadingMode = CLIP(mode, 0, 2);
	_lighting = (_shadingMode != 0);
	static const char *kNames[3] = { "Flat Unlit", "Crisp Faceted Vector", "Smooth Gouraud" };
	debug(kDebug_INFO, "Shading mode: %s", kNames[_shadingMode]);
}

void Render::setVideoFilter(int mode) {
	_videoFilter = CLIP(mode, 0, 2);
}

void Render::setLinearTextures(bool linear) {
	_gl.flushFrame();
	_linearTextures = linear;
	_textureCache.setLinearFilter(linear);
}

int Render::dumpActiveTexturesToMods() {
	return _textureCache.dumpTexturesToMods();
}

int Render::getModdedTextureCount() const {
	return _textureCache._moddedCount;
}

static bool applyFlatColor(const uint8_t *clut, int color, int shadingMode, bool projLightingAllowed, int &outLightMode) {
	outLightMode = 0;
	switch (color) {
	case kFlatColorRed:    _gl.setColor4ub(255, 0, 0, 127); return true;
	case kFlatColorGreen:  _gl.setColor4ub(0, 255, 0, 127); return true;
	case kFlatColorYellow: _gl.setColor4ub(255, 255, 0, 127); return true;
	case kFlatColorBlue:   _gl.setColor4ub(0, 0, 255, 127); return true;
	case kFlatColorShadow: _gl.setColor4ub(0, 0, 0, 63); return true;
	case kFlatColorLight:  _gl.setColor4ub(255, 255, 255, 63); return true;
	case kFlatColorLight9: _gl.setColor4ub(255, 255, 255, 127); return true;
	default:
		if (color >= 0 && color < 256) {
			if (projLightingAllowed) {
				outLightMode = shadingMode;
			}
			_gl.setColor4ub(clut[color * 3], clut[color * 3 + 1], clut[color * 3 + 2], color == 0 ? 0 : 255);
			return true;
		}
		warning("Render::drawPolygonFlat() unhandled color %d", color);
		return false;
	}
}

void Render::drawPolygonFlat(const Vertex *vertices, int verticesCount, int color) {
	int lightMode = 0;
	if (!applyFlatColor(_clut, color, _shadingMode, _gl.projLightingAllowed, lightMode)) {
		return;
	}
	emitTriFan3i(vertices, verticesCount, lightMode, _fog && _gl.projFogAllowed);
}

void Render::drawPolygonFlatF(const float *xyz, int verticesCount, int color) {
	int lightMode = 0;
	// Vertex-morphed floats don't carry 3-bit normals; always use crisp faceted (1) or unlit (0)
	const int effectiveMode = (_shadingMode == 0) ? 0 : 1;
	if (!applyFlatColor(_clut, color, effectiveMode, _gl.projLightingAllowed, lightMode)) {
		return;
	}
	emitTriFan3f(xyz, verticesCount, lightMode, _fog && _gl.projFogAllowed);
}

void Render::drawPolygonTexture(const Vertex *vertices, int verticesCount, int primitive, const uint8_t *texData, int texW, int texH, int16_t texKey) {
	assert(vertices && verticesCount >= 4);
	_gl.setColor4ub(255, 255, 255, 255);
	Texture *t = _textureCache.getCachedTexture(texKey, texData, texW, texH);
	const float tx = t->u;
	const float ty = t->v;
	const bool useFog = _fog && _gl.projFogAllowed;
	switch (primitive) {
	case 0:
	case 2: {
		const float uv[] = { 0.0f, 0.0f, tx, 0.0f, tx, ty, 0.0f, ty };
		emitQuadTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 1: {
		const float uv[] = { tx * 0.5f, 0.0f, tx, ty, 0.0f, ty };
		emitTriTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 3:
	case 5: {
		const float uv[] = { tx, 0.0f, tx, ty, 0.0f, ty, 0.0f, 0.0f };
		emitQuadTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 4: {
		const float uv[] = { tx, ty, 0.0f, ty, tx * 0.5f, 0.0f };
		emitTriTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 6:
	case 8: {
		const float uv[] = { tx, ty, 0.0f, ty, 0.0f, 0.0f, tx, 0.0f };
		emitQuadTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 7: {
		const float uv[] = { 0.0f, ty, tx * 0.5f, 0.0f, tx, ty };
		emitTriTex3i(vertices, uv, t->id, useFog);
		break;
	}
	case 9:
	case 10: {
		const float uv[] = { 0.0f, 0.0f, 0.0f, ty, tx, ty, tx, 0.0f };
		emitQuadTex3i(vertices, uv, t->id, useFog);
		break;
	}
	default:
		warning("Render::drawPolygonTexture() unhandled primitive %d", primitive);
		break;
	}
}

void Render::drawParticle(const Vertex *pos, int color) {
	drawParticleF((float)pos->x, (float)pos->y, (float)pos->z, color);
}

void Render::drawParticleF(float x, float y, float z, int color) {
	switch (color) {
	case kFlatColorRed:
		_gl.setColor4ub(255, 0, 0, 127);
		break;
	case kFlatColorGreen:
		_gl.setColor4ub(0, 255, 0, 127);
		break;
	case kFlatColorYellow:
		_gl.setColor4ub(255, 255, 0, 127);
		break;
	case kFlatColorBlue:
		_gl.setColor4ub(0, 0, 255, 127);
		break;
	case kFlatColorShadow:
		_gl.setColor4ub(0, 0, 0, 127);
		break;
	case kFlatColorLight:
		_gl.setColor4ub(255, 255, 255, 63);
		break;
	case kFlatColorLight9:
		_gl.setColor4ub(255, 255, 255, 127);
		break;
	default:
		if (color >= 0 && color < 256) {
			_gl.setColor4ub(_clut[color * 3], _clut[color * 3 + 1], _clut[color * 3 + 2], color == 0 ? 0 : 255);
		} else {
			warning("Render::drawParticle() unhandled color %d", color);
			return;
		}
		break;
	}
	GpuVertex v = makeVert(x, y, z, 0, 0, 0, 0, 0);
	_gl.drawPrimitives(GL_POINTS, &v, 1, false, 0, false, _fog && _gl.projFogAllowed, 4.0f);
}

void Render::drawSprite(int x, int y, const uint8_t *texData, int texW, int texH, int primitive, int16_t texKey, uint8_t transparentScale) {
	_gl.setColor4ub(255, 255, 255, transparentScale);
	Texture *t = _textureCache.getCachedTexture(texKey, texData, texW, texH);
	switch (primitive) {
	case 0: {
		const float uv[] = { 0.0f, 0.0f, t->u, 0.0f, t->u, t->v, 0.0f, t->v };
		emitQuadTex2i(x, y, texW, texH, uv, t->id, false);
		break;
	}
	case 9: {
		const float uv[] = { 0.0f, 0.0f, 0.0f, t->v, t->u, t->v, t->u, 0.0f };
		emitQuadTex2i(x, y, texW, texH, uv, t->id, false);
		break;
	}
	default:
		warning("Render::drawSprite() unhandled primitive %d", primitive);
		break;
	}
}

void Render::drawRectangle(int x, int y, int w, int h, int color) {
	assert(color >= 0 && color < 256);
	_gl.setColor4ub(_clut[color * 3], _clut[color * 3 + 1], _clut[color * 3 + 2], color == 0 ? 0 : 255);
	emitQuad2i(x, y, w, h, false);
}

void Render::drawRectangleRGBA(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	_gl.setColor4ub(r, g, b, a);
	emitQuad2i(x, y, w, h, false);
}

void Render::copyToOverlay(int x, int y, int w, int h, const uint8_t *data, bool rgb, const uint8_t *pal) {
	if (_overlay.tex && !_gl.drawCmds.empty()) {
		_gl.flushFrame();
	}
	_overlay.x = x;
	_overlay.y = y;
	_overlay.w = w;
	_overlay.h = h;
	if (!_overlay.tex) {
		_overlay.rgbTex = rgb;
		_overlay.tex = _textureCache.createTexture(data, w, h, rgb, pal);
	} else {
		_textureCache.updateTexture(_overlay.tex, data, w, h, rgb, pal);
	}
}

void Render::setIgnoreDepth(bool ignoreDepth) {
	_drawObjectIgnoreDepth = ignoreDepth;
	_gl.ignoreDepth = ignoreDepth;
}

void Render::beginObjectDraw(int x, int y, int z, int ry, int shift) {
	const float div = (float)(1 << shift);
	beginObjectDrawF(x / div, y / div, z / div, ry * 360.0f / 1024.0f);
}

void Render::beginObjectDrawF(float x, float y, float z, float yawDegrees) {
	_gl.savedModelView = _gl.modelView;
	_gl.inObjectDraw = true;
	Mat4 obj = Mat4::translate(x, y, z);
	obj = Mat4::multiply(obj, Mat4::rotateY(yawDegrees));
	obj = Mat4::multiply(obj, Mat4::scale(1.0f / 8.0f, 1.0f / 2.0f, 1.0f / 8.0f));
	_gl.modelView = Mat4::multiply(_gl.modelView, obj);
}

void Render::endObjectDraw() {
	if (_gl.inObjectDraw) {
		_gl.modelView = _gl.savedModelView;
		_gl.inObjectDraw = false;
	}
}

void Render::setOverlayBlendColor(int r, int g, int b) {
	_overlay.r = r;
	_overlay.g = g;
	_overlay.b = b;
}

void Render::resizeOverlay(int w, int h, bool rgb, int displayWidth, int displayHeight) {
	if (w != _overlay.w || h != _overlay.h || rgb != _overlay.rgbTex) {
		if (_overlay.tex) {
			_gl.flushFrame();
			_textureCache.destroyTexture(_overlay.tex);
			_overlay.tex = 0;
		}
	}
	_overlay.displayWidth  = displayWidth  == 0 ? w : displayWidth;
	_overlay.displayHeight = displayHeight == 0 ? h : displayHeight;
}

void Render::setPaletteScale(bool greyScale, int rgbScale) {
	_paletteGreyScale = greyScale;
	_paletteRgbScale = rgbScale;
}

void Render::setPalette(const uint8_t *pal, int offset, int count) {
	int color = 3 * offset;
	for (int i = 0; i < count; ++i) {
		int r = pal[0];
		int g = pal[1];
		int b = pal[2];
		pal += 3;
		if (_paletteGreyScale) {
			const int grey = (r * 30 + g * 59 + b * 11) / 100;
			r = g = b = grey;
		}
		if (_paletteRgbScale != 256) {
			r = CLIP((r * _paletteRgbScale) >> 8, 0, 255);
			g = CLIP((g * _paletteRgbScale) >> 8, 0, 255);
			b = CLIP((b * _paletteRgbScale) >> 8, 0, 255);
		}
		_clut[color + 0] = (uint8_t)r;
		_clut[color + 1] = (uint8_t)g;
		_clut[color + 2] = (uint8_t)b;
		color += 3;
	}
	_textureCache.setPalette(_clut);
}

void Render::clearScreen() {
	_gl.flushFrame();
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (_viewport.changed) {
		_viewport.changed = false;
		const int vw = (_viewport.w * _viewport.wScale) >> 8;
		const int vh = (_viewport.h * _viewport.hScale) >> 8;
		const int vx = _viewport.x + (_viewport.w - vw) / 2;
		const int vy = _viewport.y + (_viewport.h - vh) / 2;
		glViewport(vx, vy, vw, vh);
	}
}

void Render::setupProjection(int mode) {
	// Hor+ widescreen scaling relative to canonical 4:3
	const float aspect43 = 4.0f / 3.0f;
	const float horScale = (_screenAspect > aspect43) ? (_screenAspect / aspect43) : 1.0f;
	const float aspect2D = _screenAspect / aspect43; // >1 on widescreen => pillarbox 2D/cutscenes cleanly
	const float classicVertAspect = 1.5f;

	switch (mode) {
	case kProj2D: {
		if (aspect2D >= 1.0f) {
			_gl.projection = Mat4::ortho(-aspect2D, aspect2D, (float)kOverlayHeight, 0.0f, -1.0f, 1.0f);
		} else {
			const float inv = (aspect2D > 0.05f) ? (1.0f / aspect2D) : 1.0f;
			const float padY = ((float)kOverlayHeight * (inv - 1.0f)) * 0.5f;
			_gl.projection = Mat4::ortho(-1.0f, 1.0f, (float)kOverlayHeight + padY, -padY, -1.0f, 1.0f);
		}
		_gl.modelView = Mat4::multiply(Mat4::translate(-1.0f, 0.0f, 0.0f), Mat4::scale(2.0f / kOverlayWidth, 1.0f, 1.0f));
		_gl.projFogAllowed = false;
		_gl.projLightingAllowed = false;
		_gl.projDynLightsAllowed = false;
		break;
	}

	case kProjMenu: {
		const float halfW = 0.5f * horScale;
		_gl.projection = Mat4::multiply(
			Mat4::frustum(-halfW, halfW, -classicVertAspect * 0.5f, 0.0f, 1.0f, 512.0f),
			Mat4::translate(0.0f, 0.0f, -20.0f));
		_gl.modelView = Mat4::multiply(
			Mat4::scale(1.0f, -0.5f, 1.0f),
			Mat4::translate(0.0f, 14.0f, -72.0f));
		_gl.projFogAllowed = false;
		_gl.projLightingAllowed = true;
		_gl.projDynLightsAllowed = false;
		break;
	}

	case kProjInstall: {
		const float halfW = 0.5f * horScale;
		_gl.projection = Mat4::multiply(
			Mat4::frustum(-halfW, halfW, -classicVertAspect * 0.5f, 0.0f, 1.0f, 4096.0f),
			Mat4::translate(0.0f, 0.0f, -64.0f));
		_gl.modelView = Mat4::translate(0.0f, -1024.0f, -3092.0f);
		_gl.projFogAllowed = false;
		_gl.projLightingAllowed = true;
		_gl.projDynLightsAllowed = false;
		break;
	}

	case kProjGame: {
		if (!_gl.drawCmds.empty()) {
			_gl.flushFrame();
		}
		Mat4 proj;
		if (_fov != 0.0f) {
			const float h = -tanf(_fov * 0.5f) * 7.5f;
			const float w = (classicVertAspect * h * 0.5f) * horScale;
			proj = Mat4::frustum(w, -w, h, 0.0f, 1.0f, 1024.0f);
		} else {
			const float halfW = 0.5f * horScale;
			proj = Mat4::frustum(-halfW, halfW, -classicVertAspect * 0.5f, 0.0f, 1.0f, 1024.0f);
		}
		_gl.projection = Mat4::multiply(proj, Mat4::translate(0.0f, 0.0f, -16.0f));

		Mat4 mv = Mat4::scale(1.0f, -0.5f, -1.0f);
		mv = Mat4::multiply(mv, Mat4::rotateY(_cameraPitch));
		mv = Mat4::multiply(mv, Mat4::translate(-_cameraPos.x, _cameraPos.y, -_cameraPos.z));
		_gl.viewMatrix = mv;
		_gl.modelView = mv;
		_gl.projFogAllowed = true;
		_gl.projLightingAllowed = true;
		_gl.projDynLightsAllowed = true;
		_gl.dynLightsUploaded = false;
		break;
	}
	}
}

void Render::drawOverlay() {
	const bool hasOverlayTexture = (_overlay.tex != 0);
	const bool hasOverlayColor = (_overlay.r != 255 || _overlay.g != 255 || _overlay.b != 255);

	if (hasOverlayTexture || hasOverlayColor) {
		const bool prevIgnoreDepth = _drawObjectIgnoreDepth;
		setIgnoreDepth(true);

		const float aspect2D = _screenAspect / (4.0f / 3.0f);
		if (aspect2D >= 1.0f) {
			_gl.projection = Mat4::ortho(-aspect2D, aspect2D, 0.0f, (float)_overlay.displayHeight, -1.0f, 1.0f);
		} else {
			const float inv = (aspect2D > 0.05f) ? (1.0f / aspect2D) : 1.0f;
			const float padY = ((float)_overlay.displayHeight * (inv - 1.0f)) * 0.5f;
			_gl.projection = Mat4::ortho(-1.0f, 1.0f, -padY, (float)_overlay.displayHeight + padY, -1.0f, 1.0f);
		}
		_gl.modelView = Mat4::identity();
		_gl.projFogAllowed = false;
		_gl.projLightingAllowed = false;
		_gl.projDynLightsAllowed = false;

		if (hasOverlayTexture) {
			_gl.setColor4ub(255, 255, 255, 255);
			const float tU = _overlay.tex->u;
			const float tV = _overlay.tex->v;
			assert(tU != 0.0f && tV != 0.0f);
			const float uv[] = { 0.0f, 0.0f, tU, 0.0f, tU, tV, 0.0f, tV };
			const GLint filter = (_videoFilter == 0) ? GL_NEAREST : GL_LINEAR;
			glBindTexture(GL_TEXTURE_2D, _overlay.tex->id);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
			_gl.curVideoFilter = _videoFilter;
			_gl.curOverlayTexHeight = (float)_overlay.h;
			emitQuadTex2i(-1, _overlay.y, 2, _overlay.h, uv, _overlay.tex->id, false);
			_gl.curVideoFilter = 0;
		}
		if (hasOverlayColor) {
			_gl.setColor4ub((uint8_t)_overlay.r, (uint8_t)_overlay.g, (uint8_t)_overlay.b, 191);
			emitQuad2i(-1, 0, 2, _overlay.displayHeight, false);
			_overlay.r = _overlay.g = _overlay.b = 255;
		}
		setIgnoreDepth(prevIgnoreDepth);
	}

	_gl.flushFrame();

	++_framesCount;
	if ((_framesCount & 31) == 0) {
		const uint64_t t1 = SDL_GetTicks64();
		const uint64_t msecs = t1 - _frameTimeStampMs;
		_frameTimeStampMs = t1;
		if (msecs != 0) {
			_framesPerSec = (int)(1000.0 * 32.0 / (double)msecs);
		}
	}
}

const uint8_t *Render::captureScreen(int *w, int *h) {
	_gl.flushFrame();
	if (!_screenshotBuf) {
		_screenshotBuf = (uint8_t *)calloc(_w * _h, 4);
	}
	if (_screenshotBuf) {
		glReadPixels(0, 0, _w, _h, GL_RGBA, GL_UNSIGNED_BYTE, _screenshotBuf);
		*w = _w;
		*h = _h;
	}
	return _screenshotBuf;
}
