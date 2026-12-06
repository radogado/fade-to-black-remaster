/*
 * Unified OpenGL 3.3 Core (Desktop) / OpenGL ES 3.0 & WebGL 2.0 (Emscripten) loader
 */

#include <SDL.h>
#include <stdio.h>
#include "gl_funcs.h"

#ifdef F2B_NEED_GL_LOADER

PFNGLCREATESHADERPROC             f2b_glCreateShader = nullptr;
PFNGLSHADERSOURCEPROC             f2b_glShaderSource = nullptr;
PFNGLCOMPILESHADERPROC            f2b_glCompileShader = nullptr;
PFNGLGETSHADERIVPROC              f2b_glGetShaderiv = nullptr;
PFNGLGETSHADERINFOLOGPROC         f2b_glGetShaderInfoLog = nullptr;
PFNGLDELETESHADERPROC             f2b_glDeleteShader = nullptr;

PFNGLCREATEPROGRAMPROC            f2b_glCreateProgram = nullptr;
PFNGLATTACHSHADERPROC             f2b_glAttachShader = nullptr;
PFNGLLINKPROGRAMPROC              f2b_glLinkProgram = nullptr;
PFNGLGETPROGRAMIVPROC             f2b_glGetProgramiv = nullptr;
PFNGLGETPROGRAMINFOLOGPROC        f2b_glGetProgramInfoLog = nullptr;
PFNGLUSEPROGRAMPROC               f2b_glUseProgram = nullptr;
PFNGLDELETEPROGRAMPROC            f2b_glDeleteProgram = nullptr;

PFNGLGETUNIFORMLOCATIONPROC       f2b_glGetUniformLocation = nullptr;
PFNGLUNIFORM1IPROC                f2b_glUniform1i = nullptr;
PFNGLUNIFORM1FPROC                f2b_glUniform1f = nullptr;
PFNGLUNIFORM3FVPROC               f2b_glUniform3fv = nullptr;
PFNGLUNIFORM4FVPROC               f2b_glUniform4fv = nullptr;
PFNGLUNIFORMMATRIX4FVPROC         f2b_glUniformMatrix4fv = nullptr;

PFNGLGENVERTEXARRAYSPROC          f2b_glGenVertexArrays = nullptr;
PFNGLBINDVERTEXARRAYPROC          f2b_glBindVertexArray = nullptr;
PFNGLDELETEVERTEXARRAYSPROC       f2b_glDeleteVertexArrays = nullptr;

PFNGLGENBUFFERSPROC               f2b_glGenBuffers = nullptr;
PFNGLBINDBUFFERPROC               f2b_glBindBuffer = nullptr;
PFNGLBUFFERDATAPROC               f2b_glBufferData = nullptr;
PFNGLBUFFERSUBDATAPROC            f2b_glBufferSubData = nullptr;
PFNGLDELETEBUFFERSPROC            f2b_glDeleteBuffers = nullptr;

PFNGLENABLEVERTEXATTRIBARRAYPROC  f2b_glEnableVertexAttribArray = nullptr;
PFNGLVERTEXATTRIBPOINTERPROC      f2b_glVertexAttribPointer = nullptr;
PFNGLACTIVETEXTUREPROC            f2b_glActiveTexture = nullptr;

template <typename T>
static bool loadProc(T &fn, const char *name) {
	fn = reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
	if (!fn) {
		fprintf(stderr, "Failed to load OpenGL function: %s\n", name);
		return false;
	}
	return true;
}

bool f2bLoadGLFunctions() {
	bool ok = true;
	ok &= loadProc(f2b_glCreateShader, "glCreateShader");
	ok &= loadProc(f2b_glShaderSource, "glShaderSource");
	ok &= loadProc(f2b_glCompileShader, "glCompileShader");
	ok &= loadProc(f2b_glGetShaderiv, "glGetShaderiv");
	ok &= loadProc(f2b_glGetShaderInfoLog, "glGetShaderInfoLog");
	ok &= loadProc(f2b_glDeleteShader, "glDeleteShader");

	ok &= loadProc(f2b_glCreateProgram, "glCreateProgram");
	ok &= loadProc(f2b_glAttachShader, "glAttachShader");
	ok &= loadProc(f2b_glLinkProgram, "glLinkProgram");
	ok &= loadProc(f2b_glGetProgramiv, "glGetProgramiv");
	ok &= loadProc(f2b_glGetProgramInfoLog, "glGetProgramInfoLog");
	ok &= loadProc(f2b_glUseProgram, "glUseProgram");
	ok &= loadProc(f2b_glDeleteProgram, "glDeleteProgram");

	ok &= loadProc(f2b_glGetUniformLocation, "glGetUniformLocation");
	ok &= loadProc(f2b_glUniform1i, "glUniform1i");
	ok &= loadProc(f2b_glUniform1f, "glUniform1f");
	ok &= loadProc(f2b_glUniform3fv, "glUniform3fv");
	ok &= loadProc(f2b_glUniform4fv, "glUniform4fv");
	ok &= loadProc(f2b_glUniformMatrix4fv, "glUniformMatrix4fv");

	ok &= loadProc(f2b_glGenVertexArrays, "glGenVertexArrays");
	ok &= loadProc(f2b_glBindVertexArray, "glBindVertexArray");
	ok &= loadProc(f2b_glDeleteVertexArrays, "glDeleteVertexArrays");

	ok &= loadProc(f2b_glGenBuffers, "glGenBuffers");
	ok &= loadProc(f2b_glBindBuffer, "glBindBuffer");
	ok &= loadProc(f2b_glBufferData, "glBufferData");
	ok &= loadProc(f2b_glBufferSubData, "glBufferSubData");
	ok &= loadProc(f2b_glDeleteBuffers, "glDeleteBuffers");

	ok &= loadProc(f2b_glEnableVertexAttribArray, "glEnableVertexAttribArray");
	ok &= loadProc(f2b_glVertexAttribPointer, "glVertexAttribPointer");
	ok &= loadProc(f2b_glActiveTexture, "glActiveTexture");
	return ok;
}

#else

bool f2bLoadGLFunctions() {
	return true;
}

#endif
