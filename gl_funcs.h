/*
 * Unified OpenGL 3.3 Core (Desktop) / OpenGL ES 3.0 & WebGL 2.0 (Emscripten) loader
 */

#ifndef GL_FUNCS_H__
#define GL_FUNCS_H__

#if defined(__EMSCRIPTEN__)
#include <GLES3/gl3.h>
#define F2B_GL_ES3 1
#elif defined(__APPLE__)
#ifndef GL_SILENCE_DEPRECATION
#define GL_SILENCE_DEPRECATION
#endif
#include <OpenGL/gl3.h>
#define F2B_GL_DESKTOP_CORE 1
#else
#include <SDL_opengl.h>
#define F2B_GL_DESKTOP_CORE 1
#define F2B_NEED_GL_LOADER 1
#endif

#ifdef F2B_NEED_GL_LOADER

// Dynamically loaded OpenGL 3.3 Core entry points (via SDL_GL_GetProcAddress)
extern PFNGLCREATESHADERPROC             f2b_glCreateShader;
extern PFNGLSHADERSOURCEPROC             f2b_glShaderSource;
extern PFNGLCOMPILESHADERPROC            f2b_glCompileShader;
extern PFNGLGETSHADERIVPROC              f2b_glGetShaderiv;
extern PFNGLGETSHADERINFOLOGPROC         f2b_glGetShaderInfoLog;
extern PFNGLDELETESHADERPROC             f2b_glDeleteShader;

extern PFNGLCREATEPROGRAMPROC            f2b_glCreateProgram;
extern PFNGLATTACHSHADERPROC             f2b_glAttachShader;
extern PFNGLLINKPROGRAMPROC              f2b_glLinkProgram;
extern PFNGLGETPROGRAMIVPROC             f2b_glGetProgramiv;
extern PFNGLGETPROGRAMINFOLOGPROC        f2b_glGetProgramInfoLog;
extern PFNGLUSEPROGRAMPROC               f2b_glUseProgram;
extern PFNGLDELETEPROGRAMPROC            f2b_glDeleteProgram;

extern PFNGLGETUNIFORMLOCATIONPROC       f2b_glGetUniformLocation;
extern PFNGLUNIFORM1IPROC                f2b_glUniform1i;
extern PFNGLUNIFORM1FPROC                f2b_glUniform1f;
extern PFNGLUNIFORM3FVPROC               f2b_glUniform3fv;
extern PFNGLUNIFORM4FVPROC               f2b_glUniform4fv;
extern PFNGLUNIFORMMATRIX4FVPROC         f2b_glUniformMatrix4fv;

extern PFNGLGENVERTEXARRAYSPROC          f2b_glGenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC          f2b_glBindVertexArray;
extern PFNGLDELETEVERTEXARRAYSPROC       f2b_glDeleteVertexArrays;

extern PFNGLGENBUFFERSPROC               f2b_glGenBuffers;
extern PFNGLBINDBUFFERPROC               f2b_glBindBuffer;
extern PFNGLBUFFERDATAPROC               f2b_glBufferData;
extern PFNGLBUFFERSUBDATAPROC            f2b_glBufferSubData;
extern PFNGLDELETEBUFFERSPROC            f2b_glDeleteBuffers;

extern PFNGLENABLEVERTEXATTRIBARRAYPROC  f2b_glEnableVertexAttribArray;
extern PFNGLVERTEXATTRIBPOINTERPROC      f2b_glVertexAttribPointer;
extern PFNGLACTIVETEXTUREPROC            f2b_glActiveTexture;

#define glCreateShader             f2b_glCreateShader
#define glShaderSource             f2b_glShaderSource
#define glCompileShader            f2b_glCompileShader
#define glGetShaderiv              f2b_glGetShaderiv
#define glGetShaderInfoLog         f2b_glGetShaderInfoLog
#define glDeleteShader             f2b_glDeleteShader

#define glCreateProgram            f2b_glCreateProgram
#define glAttachShader             f2b_glAttachShader
#define glLinkProgram              f2b_glLinkProgram
#define glGetProgramiv             f2b_glGetProgramiv
#define glGetProgramInfoLog        f2b_glGetProgramInfoLog
#define glUseProgram               f2b_glUseProgram
#define glDeleteProgram            f2b_glDeleteProgram

#define glGetUniformLocation       f2b_glGetUniformLocation
#define glUniform1i                f2b_glUniform1i
#define glUniform1f                f2b_glUniform1f
#define glUniform3fv               f2b_glUniform3fv
#define glUniform4fv               f2b_glUniform4fv
#define glUniformMatrix4fv         f2b_glUniformMatrix4fv

#define glGenVertexArrays          f2b_glGenVertexArrays
#define glBindVertexArray          f2b_glBindVertexArray
#define glDeleteVertexArrays       f2b_glDeleteVertexArrays

#define glGenBuffers               f2b_glGenBuffers
#define glBindBuffer               f2b_glBindBuffer
#define glBufferData               f2b_glBufferData
#define glBufferSubData            f2b_glBufferSubData
#define glDeleteBuffers            f2b_glDeleteBuffers

#define glEnableVertexAttribArray  f2b_glEnableVertexAttribArray
#define glVertexAttribPointer      f2b_glVertexAttribPointer
#ifndef glActiveTexture
#define glActiveTexture            f2b_glActiveTexture
#endif

#endif // F2B_NEED_GL_LOADER

bool f2bLoadGLFunctions();

#endif // GL_FUNCS_H__
