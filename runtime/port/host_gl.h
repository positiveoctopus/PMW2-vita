/* OpenGL pour le périphérique Direct3D 8 de la couche portable (host_port_d3d8_dev.c) :
 *   Vita : vitaGL (sous-ensemble d'OpenGL avec pipeline fixe émulé, au-dessus de GXM) ;
 *   PC   : le vrai OpenGL (opengl32), pour mettre au point le même code sans la console.
 * Sur PC, les fonctions postérieures à OpenGL 1.1 sont chargées par host_os_win.c. */
#ifndef HOST_GL_H
#define HOST_GL_H

#if defined(__vita__)
#include <vitaGL.h>
#define HOST_DEPTH_RANGE(a, b) glDepthRangef((a), (b))
#define HOST_CLEAR_DEPTH(z)    glClearDepthf(z)
#elif defined(__linux__)                 /* Linux test build: OSMesa exports the functions directly */
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#define HOST_DEPTH_RANGE(a, b) glDepthRange((a), (b))
#define HOST_CLEAR_DEPTH(z)    glClearDepth(z)
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#define HOST_DEPTH_RANGE(a, b) glDepthRange((a), (b))
#define HOST_CLEAR_DEPTH(z)    glClearDepth(z)

#include <stddef.h>
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MIRRORED_REPEAT 0x8370
#define GL_BGRA 0x80E1
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_TEXTURE0 0x84C0
#define GL_MAX_TEXTURE_UNITS 0x84E2
#define GL_COMBINE 0x8570
#define GL_COMBINE_RGB 0x8571
#define GL_COMBINE_ALPHA 0x8572
#define GL_RGB_SCALE 0x8573
#define GL_ADD_SIGNED 0x8574
#define GL_INTERPOLATE 0x8575
#define GL_CONSTANT 0x8576
#define GL_PRIMARY_COLOR 0x8577
#define GL_PREVIOUS 0x8578
#define GL_SRC0_RGB 0x8580
#define GL_SRC1_RGB 0x8581
#define GL_SRC2_RGB 0x8582
#define GL_SRC0_ALPHA 0x8588
#define GL_SRC1_ALPHA 0x8589
#define GL_SRC2_ALPHA 0x858A
#define GL_OPERAND0_RGB 0x8590
#define GL_OPERAND1_RGB 0x8591
#define GL_OPERAND2_RGB 0x8592
#define GL_OPERAND0_ALPHA 0x8598
#define GL_OPERAND1_ALPHA 0x8599
#define GL_OPERAND2_ALPHA 0x859A
#define GL_SUBTRACT 0x84E7
#define GL_DOT3_RGB 0x86AE
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_STENCIL_ATTACHMENT 0x8D20
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_FUNC_ADD 0x8006
#define GL_MIN 0x8007
#define GL_MAX 0x8008
#define GL_FUNC_SUBTRACT 0x800A
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3

#define HOST_GL_FUNCS(X) \
    X(void, glActiveTexture, (GLenum)) \
    X(void, glClientActiveTexture, (GLenum)) \
    X(void, glGenFramebuffers, (GLsizei, GLuint *)) \
    X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
    X(void, glBindFramebuffer, (GLenum, GLuint)) \
    X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(GLenum, glCheckFramebufferStatus, (GLenum)) \
    X(void, glGenRenderbuffers, (GLsizei, GLuint *)) \
    X(void, glDeleteRenderbuffers, (GLsizei, const GLuint *)) \
    X(void, glBindRenderbuffer, (GLenum, GLuint)) \
    X(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
    X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(void, glBlendEquation, (GLenum)) \
    X(void, glCompressedTexImage2D, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void *)) \
    X(GLuint, glCreateShader, (GLenum)) \
    X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    X(void, glCompileShader, (GLuint)) \
    X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
    X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLuint, glCreateProgram, (void)) \
    X(void, glAttachShader, (GLuint, GLuint)) \
    X(void, glLinkProgram, (GLuint)) \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(void, glUseProgram, (GLuint)) \
    X(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
    X(GLint, glGetAttribLocation, (GLuint, const GLchar *)) \
    X(void, glUniform1i, (GLint, GLint)) \
    X(void, glUniform1f, (GLint, GLfloat)) \
    X(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
    X(void, glUniform4fv, (GLint, GLsizei, const GLfloat *)) \
    X(void, glEnableVertexAttribArray, (GLuint)) \
    X(void, glDisableVertexAttribArray, (GLuint)) \
    X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void, glGenBuffers, (GLsizei, GLuint *)) \
    X(void, glDeleteBuffers, (GLsizei, const GLuint *)) \
    X(void, glBindBuffer, (GLenum, GLuint)) \
    X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *))

#define HOST_GL_DECL(ret, name, args) extern ret(APIENTRY *host_##name) args;
HOST_GL_FUNCS(HOST_GL_DECL)
#undef HOST_GL_DECL
#define glActiveTexture host_glActiveTexture
#define glClientActiveTexture host_glClientActiveTexture
#define glGenFramebuffers host_glGenFramebuffers
#define glDeleteFramebuffers host_glDeleteFramebuffers
#define glBindFramebuffer host_glBindFramebuffer
#define glFramebufferTexture2D host_glFramebufferTexture2D
#define glCheckFramebufferStatus host_glCheckFramebufferStatus
#define glGenRenderbuffers host_glGenRenderbuffers
#define glDeleteRenderbuffers host_glDeleteRenderbuffers
#define glBindRenderbuffer host_glBindRenderbuffer
#define glRenderbufferStorage host_glRenderbufferStorage
#define glFramebufferRenderbuffer host_glFramebufferRenderbuffer
#define glBlendEquation host_glBlendEquation
#define glCompressedTexImage2D host_glCompressedTexImage2D
#define glCreateShader host_glCreateShader
#define glShaderSource host_glShaderSource
#define glCompileShader host_glCompileShader
#define glGetShaderiv host_glGetShaderiv
#define glGetShaderInfoLog host_glGetShaderInfoLog
#define glCreateProgram host_glCreateProgram
#define glAttachShader host_glAttachShader
#define glLinkProgram host_glLinkProgram
#define glGetProgramiv host_glGetProgramiv
#define glGetProgramInfoLog host_glGetProgramInfoLog
#define glUseProgram host_glUseProgram
#define glGetUniformLocation host_glGetUniformLocation
#define glGetAttribLocation host_glGetAttribLocation
#define glUniform1i host_glUniform1i
#define glUniform1f host_glUniform1f
#define glUniform2f host_glUniform2f
#define glUniform4fv host_glUniform4fv
#define glEnableVertexAttribArray host_glEnableVertexAttribArray
#define glDisableVertexAttribArray host_glDisableVertexAttribArray
#define glVertexAttribPointer host_glVertexAttribPointer
#define glGenBuffers host_glGenBuffers
#define glDeleteBuffers host_glDeleteBuffers
#define glBindBuffer host_glBindBuffer
#define glBufferData host_glBufferData
#define glBufferSubData host_glBufferSubData
#endif

#endif
