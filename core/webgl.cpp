// Generado por tools/gen_webgl.py
// Web2Native — WebGL: cada función de JS llama a la de OpenGL. Aquí se cubren las diferencias entre WebGL, OpenGL ES y OpenGL core.
#include "webgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <regex>
#ifdef _WIN32
#define W2N_GL __stdcall
#else
#define W2N_GL
#endif
namespace w2n {
struct Gl {
    void (W2N_GL *ActiveTexture)(unsigned) = nullptr;
    void (W2N_GL *AttachShader)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BindAttribLocation)(unsigned, unsigned, const char*) = nullptr;
    void (W2N_GL *BindBuffer)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BindFramebuffer)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BindRenderbuffer)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BindTexture)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BlendColor)(float, float, float, float) = nullptr;
    void (W2N_GL *BlendEquation)(unsigned) = nullptr;
    void (W2N_GL *BlendEquationSeparate)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BlendFunc)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BlendFuncSeparate)(unsigned, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *BufferData)(unsigned, intptr_t, const void*, unsigned) = nullptr;
    void (W2N_GL *BufferSubData)(unsigned, intptr_t, intptr_t, const void*) = nullptr;
    unsigned (W2N_GL *CheckFramebufferStatus)(unsigned) = nullptr;
    void (W2N_GL *Clear)(unsigned) = nullptr;
    void (W2N_GL *ClearColor)(float, float, float, float) = nullptr;
    void (W2N_GL *ClearStencil)(int) = nullptr;
    void (W2N_GL *ColorMask)(uint8_t, uint8_t, uint8_t, uint8_t) = nullptr;
    void (W2N_GL *CompileShader)(unsigned) = nullptr;
    void (W2N_GL *CopyTexImage2D)(unsigned, int, unsigned, int, int, int, int, int) = nullptr;
    void (W2N_GL *CopyTexSubImage2D)(unsigned, int, int, int, int, int, int, int) = nullptr;
    unsigned (W2N_GL *CreateProgram)() = nullptr;
    unsigned (W2N_GL *CreateShader)(unsigned) = nullptr;
    void (W2N_GL *CullFace)(unsigned) = nullptr;
    void (W2N_GL *DeleteBuffers)(int, const unsigned*) = nullptr;
    void (W2N_GL *DeleteFramebuffers)(int, const unsigned*) = nullptr;
    void (W2N_GL *DeleteProgram)(unsigned) = nullptr;
    void (W2N_GL *DeleteRenderbuffers)(int, const unsigned*) = nullptr;
    void (W2N_GL *DeleteShader)(unsigned) = nullptr;
    void (W2N_GL *DeleteTextures)(int, const unsigned*) = nullptr;
    void (W2N_GL *DepthFunc)(unsigned) = nullptr;
    void (W2N_GL *DepthMask)(uint8_t) = nullptr;
    void (W2N_GL *DetachShader)(unsigned, unsigned) = nullptr;
    void (W2N_GL *Disable)(unsigned) = nullptr;
    void (W2N_GL *DisableVertexAttribArray)(unsigned) = nullptr;
    void (W2N_GL *DrawArrays)(unsigned, int, int) = nullptr;
    void (W2N_GL *DrawElements)(unsigned, int, unsigned, void*) = nullptr;
    void (W2N_GL *Enable)(unsigned) = nullptr;
    void (W2N_GL *EnableVertexAttribArray)(unsigned) = nullptr;
    void (W2N_GL *Finish)() = nullptr;
    void (W2N_GL *Flush)() = nullptr;
    void (W2N_GL *FramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int) = nullptr;
    void (W2N_GL *FrontFace)(unsigned) = nullptr;
    void (W2N_GL *GenBuffers)(int, unsigned*) = nullptr;
    void (W2N_GL *GenFramebuffers)(int, unsigned*) = nullptr;
    void (W2N_GL *GenRenderbuffers)(int, unsigned*) = nullptr;
    void (W2N_GL *GenTextures)(int, unsigned*) = nullptr;
    void (W2N_GL *GenerateMipmap)(unsigned) = nullptr;
    void (W2N_GL *GetActiveAttrib)(unsigned, unsigned, int, int*, int*, unsigned*, char*) = nullptr;
    void (W2N_GL *GetActiveUniform)(unsigned, unsigned, int, int*, int*, unsigned*, char*) = nullptr;
    int (W2N_GL *GetAttribLocation)(unsigned, const char*) = nullptr;
    void (W2N_GL *GetBufferParameteriv)(unsigned, unsigned, int*) = nullptr;
    unsigned (W2N_GL *GetError)() = nullptr;
    void (W2N_GL *GetFloatv)(unsigned, float*) = nullptr;
    void (W2N_GL *GetIntegerv)(unsigned, int*) = nullptr;
    void (W2N_GL *GetProgramiv)(unsigned, unsigned, int*) = nullptr;
    void (W2N_GL *GetProgramInfoLog)(unsigned, int, int*, char*) = nullptr;
    void (W2N_GL *GetRenderbufferParameteriv)(unsigned, unsigned, int*) = nullptr;
    void (W2N_GL *GetShaderiv)(unsigned, unsigned, int*) = nullptr;
    void (W2N_GL *GetShaderInfoLog)(unsigned, int, int*, char*) = nullptr;
    const char* (W2N_GL *GetString)(unsigned) = nullptr;
    const char* (W2N_GL *GetStringi)(unsigned, unsigned) = nullptr;
    void (W2N_GL *GetTexParameterfv)(unsigned, unsigned, float*) = nullptr;
    void (W2N_GL *GetUniformfv)(unsigned, int, float*) = nullptr;
    void (W2N_GL *GetUniformiv)(unsigned, int, int*) = nullptr;
    int (W2N_GL *GetUniformLocation)(unsigned, const char*) = nullptr;
    void (W2N_GL *GetVertexAttribiv)(unsigned, unsigned, int*) = nullptr;
    void (W2N_GL *GetVertexAttribfv)(unsigned, unsigned, float*) = nullptr;
    void (W2N_GL *Hint)(unsigned, unsigned) = nullptr;
    uint8_t (W2N_GL *IsBuffer)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsEnabled)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsFramebuffer)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsProgram)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsRenderbuffer)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsShader)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsTexture)(unsigned) = nullptr;
    void (W2N_GL *LineWidth)(float) = nullptr;
    void (W2N_GL *LinkProgram)(unsigned) = nullptr;
    void (W2N_GL *PixelStorei)(unsigned, int) = nullptr;
    void (W2N_GL *PolygonOffset)(float, float) = nullptr;
    void (W2N_GL *ReadPixels)(int, int, int, int, unsigned, unsigned, void*) = nullptr;
    void (W2N_GL *RenderbufferStorage)(unsigned, unsigned, int, int) = nullptr;
    void (W2N_GL *SampleCoverage)(float, uint8_t) = nullptr;
    void (W2N_GL *Scissor)(int, int, int, int) = nullptr;
    void (W2N_GL *ShaderSource)(unsigned, int, const char* const*, int*) = nullptr;
    void (W2N_GL *StencilFunc)(unsigned, int, unsigned) = nullptr;
    void (W2N_GL *StencilFuncSeparate)(unsigned, unsigned, int, unsigned) = nullptr;
    void (W2N_GL *StencilMask)(unsigned) = nullptr;
    void (W2N_GL *StencilMaskSeparate)(unsigned, unsigned) = nullptr;
    void (W2N_GL *StencilOp)(unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *StencilOpSeparate)(unsigned, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (W2N_GL *TexParameterf)(unsigned, unsigned, float) = nullptr;
    void (W2N_GL *TexParameteri)(unsigned, unsigned, int) = nullptr;
    void (W2N_GL *TexSubImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (W2N_GL *UseProgram)(unsigned) = nullptr;
    void (W2N_GL *ValidateProgram)(unsigned) = nullptr;
    void (W2N_GL *VertexAttrib4f)(unsigned, float, float, float, float) = nullptr;
    void (W2N_GL *VertexAttribPointer)(unsigned, int, unsigned, uint8_t, int, void*) = nullptr;
    void (W2N_GL *Viewport)(int, int, int, int) = nullptr;
    void (W2N_GL *Uniform1f)(int, float) = nullptr;
    void (W2N_GL *Uniform2f)(int, float, float) = nullptr;
    void (W2N_GL *Uniform3f)(int, float, float, float) = nullptr;
    void (W2N_GL *Uniform4f)(int, float, float, float, float) = nullptr;
    void (W2N_GL *Uniform1i)(int, int) = nullptr;
    void (W2N_GL *Uniform2i)(int, int, int) = nullptr;
    void (W2N_GL *Uniform3i)(int, int, int, int) = nullptr;
    void (W2N_GL *Uniform4i)(int, int, int, int, int) = nullptr;
    void (W2N_GL *Uniform1ui)(int, unsigned) = nullptr;
    void (W2N_GL *Uniform2ui)(int, unsigned, unsigned) = nullptr;
    void (W2N_GL *Uniform3ui)(int, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *Uniform4ui)(int, unsigned, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *Uniform1fv)(int, int, float*) = nullptr;
    void (W2N_GL *Uniform2fv)(int, int, float*) = nullptr;
    void (W2N_GL *Uniform3fv)(int, int, float*) = nullptr;
    void (W2N_GL *Uniform4fv)(int, int, float*) = nullptr;
    void (W2N_GL *Uniform1iv)(int, int, int*) = nullptr;
    void (W2N_GL *Uniform2iv)(int, int, int*) = nullptr;
    void (W2N_GL *Uniform3iv)(int, int, int*) = nullptr;
    void (W2N_GL *Uniform4iv)(int, int, int*) = nullptr;
    void (W2N_GL *Uniform1uiv)(int, int, const unsigned*) = nullptr;
    void (W2N_GL *Uniform2uiv)(int, int, const unsigned*) = nullptr;
    void (W2N_GL *Uniform3uiv)(int, int, const unsigned*) = nullptr;
    void (W2N_GL *Uniform4uiv)(int, int, const unsigned*) = nullptr;
    void (W2N_GL *UniformMatrix2fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix3fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix4fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix2x3fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix3x2fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix2x4fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix4x2fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix3x4fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *UniformMatrix4x3fv)(int, int, uint8_t, float*) = nullptr;
    void (W2N_GL *BlitFramebuffer)(int, int, int, int, int, int, int, int, unsigned, unsigned) = nullptr;
    void (W2N_GL *FramebufferTextureLayer)(unsigned, unsigned, unsigned, int, int) = nullptr;
    void (W2N_GL *RenderbufferStorageMultisample)(unsigned, int, unsigned, int, int) = nullptr;
    void (W2N_GL *ReadBuffer)(unsigned) = nullptr;
    void (W2N_GL *DrawBuffers)(int, const unsigned*) = nullptr;
    void (W2N_GL *TexImage3D)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (W2N_GL *TexSubImage3D)(unsigned, int, int, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (W2N_GL *CopyTexSubImage3D)(unsigned, int, int, int, int, int, int, int, int) = nullptr;
    void (W2N_GL *TexStorage2D)(unsigned, int, unsigned, int, int) = nullptr;
    void (W2N_GL *TexStorage3D)(unsigned, int, unsigned, int, int, int) = nullptr;
    void (W2N_GL *CompressedTexImage2D)(unsigned, int, unsigned, int, int, int, int, void*) = nullptr;
    void (W2N_GL *CompressedTexSubImage2D)(unsigned, int, int, int, int, int, unsigned, int, void*) = nullptr;
    void (W2N_GL *CompressedTexImage3D)(unsigned, int, unsigned, int, int, int, int, int, void*) = nullptr;
    void (W2N_GL *VertexAttribIPointer)(unsigned, int, unsigned, int, void*) = nullptr;
    void (W2N_GL *VertexAttribI4i)(unsigned, int, int, int, int) = nullptr;
    void (W2N_GL *VertexAttribI4ui)(unsigned, unsigned, unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *VertexAttribDivisor)(unsigned, unsigned) = nullptr;
    void (W2N_GL *DrawArraysInstanced)(unsigned, int, int, int) = nullptr;
    void (W2N_GL *DrawElementsInstanced)(unsigned, int, unsigned, void*, int) = nullptr;
    void (W2N_GL *DrawRangeElements)(unsigned, unsigned, unsigned, int, unsigned, void*) = nullptr;
    void (W2N_GL *ClearBufferfv)(unsigned, int, float*) = nullptr;
    void (W2N_GL *ClearBufferiv)(unsigned, int, int*) = nullptr;
    void (W2N_GL *ClearBufferuiv)(unsigned, int, const unsigned*) = nullptr;
    void (W2N_GL *ClearBufferfi)(unsigned, int, float, int) = nullptr;
    void (W2N_GL *GenQueries)(int, unsigned*) = nullptr;
    void (W2N_GL *DeleteQueries)(int, const unsigned*) = nullptr;
    void (W2N_GL *BeginQuery)(unsigned, unsigned) = nullptr;
    void (W2N_GL *EndQuery)(unsigned) = nullptr;
    void (W2N_GL *GetQueryObjectuiv)(unsigned, unsigned, unsigned*) = nullptr;
    void (W2N_GL *GenSamplers)(int, unsigned*) = nullptr;
    void (W2N_GL *DeleteSamplers)(int, const unsigned*) = nullptr;
    void (W2N_GL *BindSampler)(unsigned, unsigned) = nullptr;
    void (W2N_GL *SamplerParameteri)(unsigned, unsigned, int) = nullptr;
    void (W2N_GL *SamplerParameterf)(unsigned, unsigned, float) = nullptr;
    void* (W2N_GL *FenceSync)(unsigned, unsigned) = nullptr;
    void (W2N_GL *DeleteSync)(void*) = nullptr;
    unsigned (W2N_GL *ClientWaitSync)(void*, unsigned, uint64_t) = nullptr;
    void (W2N_GL *WaitSync)(void*, unsigned, uint64_t) = nullptr;
    void (W2N_GL *GenTransformFeedbacks)(int, unsigned*) = nullptr;
    void (W2N_GL *DeleteTransformFeedbacks)(int, const unsigned*) = nullptr;
    void (W2N_GL *BindTransformFeedback)(unsigned, unsigned) = nullptr;
    void (W2N_GL *BeginTransformFeedback)(unsigned) = nullptr;
    void (W2N_GL *EndTransformFeedback)() = nullptr;
    void (W2N_GL *PauseTransformFeedback)() = nullptr;
    void (W2N_GL *ResumeTransformFeedback)() = nullptr;
    void (W2N_GL *TransformFeedbackVaryings)(unsigned, int, const char* const*, unsigned) = nullptr;
    void (W2N_GL *BindBufferBase)(unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *BindBufferRange)(unsigned, unsigned, unsigned, intptr_t, intptr_t) = nullptr;
    unsigned (W2N_GL *GetUniformBlockIndex)(unsigned, const char*) = nullptr;
    void (W2N_GL *GetActiveUniformBlockiv)(unsigned, unsigned, unsigned, int*) = nullptr;
    void (W2N_GL *GetActiveUniformBlockName)(unsigned, unsigned, int, int*, char*) = nullptr;
    void (W2N_GL *GetActiveUniformsiv)(unsigned, int, const unsigned*, unsigned, int*) = nullptr;
    void (W2N_GL *GetUniformIndices)(unsigned, int, const char* const*, unsigned*) = nullptr;
    void (W2N_GL *UniformBlockBinding)(unsigned, unsigned, unsigned) = nullptr;
    void (W2N_GL *GenVertexArrays)(int, unsigned*) = nullptr;
    void (W2N_GL *DeleteVertexArrays)(int, const unsigned*) = nullptr;
    void (W2N_GL *BindVertexArray)(unsigned) = nullptr;
    uint8_t (W2N_GL *IsVertexArray)(unsigned) = nullptr;
    void (W2N_GL *CopyBufferSubData)(unsigned, unsigned, intptr_t, intptr_t, intptr_t) = nullptr;
    void* (W2N_GL *MapBufferRange)(unsigned, intptr_t, intptr_t, unsigned) = nullptr;
    uint8_t (W2N_GL *UnmapBuffer)(unsigned) = nullptr;
    int (W2N_GL *GetFragDataLocation)(unsigned, const char*) = nullptr;
    void (W2N_GL *GetInternalformativ)(unsigned, unsigned, unsigned, int, int*) = nullptr;
    void (W2N_GL *DepthRangef)(float, float) = nullptr;
    void (W2N_GL *ClearDepthf)(float) = nullptr;
    void (W2N_GL *DepthRange)(double, double) = nullptr;
    void (W2N_GL *ClearDepth)(double) = nullptr;
    void (W2N_GL *PrimitiveRestartIndex)(unsigned) = nullptr;
    std::string load(GlContext& c) { std::string miss; auto L = [&](const char* n, auto& f, bool need) { f = (std::decay_t<decltype(f)>)c.proc(n); if (!f && need) miss += std::string(miss.empty() ? "" : ", ") + n; }; L("glActiveTexture", ActiveTexture, true); L("glAttachShader", AttachShader, true); L("glBindAttribLocation", BindAttribLocation, true); L("glBindBuffer", BindBuffer, true); L("glBindFramebuffer", BindFramebuffer, true); L("glBindRenderbuffer", BindRenderbuffer, true); L("glBindTexture", BindTexture, true); L("glBlendColor", BlendColor, true); L("glBlendEquation", BlendEquation, true); L("glBlendEquationSeparate", BlendEquationSeparate, true); L("glBlendFunc", BlendFunc, true); L("glBlendFuncSeparate", BlendFuncSeparate, true); L("glBufferData", BufferData, true); L("glBufferSubData", BufferSubData, true); L("glCheckFramebufferStatus", CheckFramebufferStatus, true); L("glClear", Clear, true); L("glClearColor", ClearColor, true); L("glClearStencil", ClearStencil, true); L("glColorMask", ColorMask, true); L("glCompileShader", CompileShader, true); L("glCopyTexImage2D", CopyTexImage2D, true); L("glCopyTexSubImage2D", CopyTexSubImage2D, true); L("glCreateProgram", CreateProgram, true); L("glCreateShader", CreateShader, true); L("glCullFace", CullFace, true); L("glDeleteBuffers", DeleteBuffers, true); L("glDeleteFramebuffers", DeleteFramebuffers, true); L("glDeleteProgram", DeleteProgram, true); L("glDeleteRenderbuffers", DeleteRenderbuffers, true); L("glDeleteShader", DeleteShader, true); L("glDeleteTextures", DeleteTextures, true); L("glDepthFunc", DepthFunc, true); L("glDepthMask", DepthMask, true); L("glDetachShader", DetachShader, true); L("glDisable", Disable, true); L("glDisableVertexAttribArray", DisableVertexAttribArray, true); L("glDrawArrays", DrawArrays, true); L("glDrawElements", DrawElements, true); L("glEnable", Enable, true); L("glEnableVertexAttribArray", EnableVertexAttribArray, true); L("glFinish", Finish, true); L("glFlush", Flush, true); L("glFramebufferRenderbuffer", FramebufferRenderbuffer, true); L("glFramebufferTexture2D", FramebufferTexture2D, true); L("glFrontFace", FrontFace, true); L("glGenBuffers", GenBuffers, true); L("glGenFramebuffers", GenFramebuffers, true); L("glGenRenderbuffers", GenRenderbuffers, true); L("glGenTextures", GenTextures, true); L("glGenerateMipmap", GenerateMipmap, true); L("glGetActiveAttrib", GetActiveAttrib, true); L("glGetActiveUniform", GetActiveUniform, true); L("glGetAttribLocation", GetAttribLocation, true); L("glGetBufferParameteriv", GetBufferParameteriv, true); L("glGetError", GetError, true); L("glGetFloatv", GetFloatv, true); L("glGetIntegerv", GetIntegerv, true); L("glGetProgramiv", GetProgramiv, true); L("glGetProgramInfoLog", GetProgramInfoLog, true); L("glGetRenderbufferParameteriv", GetRenderbufferParameteriv, true); L("glGetShaderiv", GetShaderiv, true); L("glGetShaderInfoLog", GetShaderInfoLog, true); L("glGetString", GetString, true); L("glGetStringi", GetStringi, true); L("glGetTexParameterfv", GetTexParameterfv, true); L("glGetUniformfv", GetUniformfv, true); L("glGetUniformiv", GetUniformiv, true); L("glGetUniformLocation", GetUniformLocation, true); L("glGetVertexAttribiv", GetVertexAttribiv, true); L("glGetVertexAttribfv", GetVertexAttribfv, true); L("glHint", Hint, true); L("glIsBuffer", IsBuffer, true); L("glIsEnabled", IsEnabled, true); L("glIsFramebuffer", IsFramebuffer, true); L("glIsProgram", IsProgram, true); L("glIsRenderbuffer", IsRenderbuffer, true); L("glIsShader", IsShader, true); L("glIsTexture", IsTexture, true); L("glLineWidth", LineWidth, true); L("glLinkProgram", LinkProgram, true); L("glPixelStorei", PixelStorei, true); L("glPolygonOffset", PolygonOffset, true); L("glReadPixels", ReadPixels, true); L("glRenderbufferStorage", RenderbufferStorage, true); L("glSampleCoverage", SampleCoverage, true); L("glScissor", Scissor, true); L("glShaderSource", ShaderSource, true); L("glStencilFunc", StencilFunc, true); L("glStencilFuncSeparate", StencilFuncSeparate, true); L("glStencilMask", StencilMask, true); L("glStencilMaskSeparate", StencilMaskSeparate, true); L("glStencilOp", StencilOp, true); L("glStencilOpSeparate", StencilOpSeparate, true); L("glTexImage2D", TexImage2D, true); L("glTexParameterf", TexParameterf, true); L("glTexParameteri", TexParameteri, true); L("glTexSubImage2D", TexSubImage2D, true); L("glUseProgram", UseProgram, true); L("glValidateProgram", ValidateProgram, true); L("glVertexAttrib4f", VertexAttrib4f, true); L("glVertexAttribPointer", VertexAttribPointer, true); L("glViewport", Viewport, true); L("glUniform1f", Uniform1f, true); L("glUniform2f", Uniform2f, true); L("glUniform3f", Uniform3f, true); L("glUniform4f", Uniform4f, true); L("glUniform1i", Uniform1i, true); L("glUniform2i", Uniform2i, true); L("glUniform3i", Uniform3i, true); L("glUniform4i", Uniform4i, true); L("glUniform1ui", Uniform1ui, true); L("glUniform2ui", Uniform2ui, true); L("glUniform3ui", Uniform3ui, true); L("glUniform4ui", Uniform4ui, true); L("glUniform1fv", Uniform1fv, true); L("glUniform2fv", Uniform2fv, true); L("glUniform3fv", Uniform3fv, true); L("glUniform4fv", Uniform4fv, true); L("glUniform1iv", Uniform1iv, true); L("glUniform2iv", Uniform2iv, true); L("glUniform3iv", Uniform3iv, true); L("glUniform4iv", Uniform4iv, true); L("glUniform1uiv", Uniform1uiv, true); L("glUniform2uiv", Uniform2uiv, true); L("glUniform3uiv", Uniform3uiv, true); L("glUniform4uiv", Uniform4uiv, true); L("glUniformMatrix2fv", UniformMatrix2fv, true); L("glUniformMatrix3fv", UniformMatrix3fv, true); L("glUniformMatrix4fv", UniformMatrix4fv, true); L("glUniformMatrix2x3fv", UniformMatrix2x3fv, true); L("glUniformMatrix3x2fv", UniformMatrix3x2fv, true); L("glUniformMatrix2x4fv", UniformMatrix2x4fv, true); L("glUniformMatrix4x2fv", UniformMatrix4x2fv, true); L("glUniformMatrix3x4fv", UniformMatrix3x4fv, true); L("glUniformMatrix4x3fv", UniformMatrix4x3fv, true); L("glBlitFramebuffer", BlitFramebuffer, true); L("glFramebufferTextureLayer", FramebufferTextureLayer, true); L("glRenderbufferStorageMultisample", RenderbufferStorageMultisample, true); L("glReadBuffer", ReadBuffer, true); L("glDrawBuffers", DrawBuffers, true); L("glTexImage3D", TexImage3D, true); L("glTexSubImage3D", TexSubImage3D, true); L("glCopyTexSubImage3D", CopyTexSubImage3D, true); L("glTexStorage2D", TexStorage2D, false); L("glTexStorage3D", TexStorage3D, false); L("glCompressedTexImage2D", CompressedTexImage2D, true); L("glCompressedTexSubImage2D", CompressedTexSubImage2D, true); L("glCompressedTexImage3D", CompressedTexImage3D, true); L("glVertexAttribIPointer", VertexAttribIPointer, true); L("glVertexAttribI4i", VertexAttribI4i, true); L("glVertexAttribI4ui", VertexAttribI4ui, true); L("glVertexAttribDivisor", VertexAttribDivisor, true); L("glDrawArraysInstanced", DrawArraysInstanced, true); L("glDrawElementsInstanced", DrawElementsInstanced, true); L("glDrawRangeElements", DrawRangeElements, true); L("glClearBufferfv", ClearBufferfv, true); L("glClearBufferiv", ClearBufferiv, true); L("glClearBufferuiv", ClearBufferuiv, true); L("glClearBufferfi", ClearBufferfi, true); L("glGenQueries", GenQueries, true); L("glDeleteQueries", DeleteQueries, true); L("glBeginQuery", BeginQuery, true); L("glEndQuery", EndQuery, true); L("glGetQueryObjectuiv", GetQueryObjectuiv, true); L("glGenSamplers", GenSamplers, true); L("glDeleteSamplers", DeleteSamplers, true); L("glBindSampler", BindSampler, true); L("glSamplerParameteri", SamplerParameteri, true); L("glSamplerParameterf", SamplerParameterf, true); L("glFenceSync", FenceSync, true); L("glDeleteSync", DeleteSync, true); L("glClientWaitSync", ClientWaitSync, true); L("glWaitSync", WaitSync, true); L("glGenTransformFeedbacks", GenTransformFeedbacks, false); L("glDeleteTransformFeedbacks", DeleteTransformFeedbacks, false); L("glBindTransformFeedback", BindTransformFeedback, false); L("glBeginTransformFeedback", BeginTransformFeedback, true); L("glEndTransformFeedback", EndTransformFeedback, true); L("glPauseTransformFeedback", PauseTransformFeedback, false); L("glResumeTransformFeedback", ResumeTransformFeedback, false); L("glTransformFeedbackVaryings", TransformFeedbackVaryings, true); L("glBindBufferBase", BindBufferBase, true); L("glBindBufferRange", BindBufferRange, true); L("glGetUniformBlockIndex", GetUniformBlockIndex, true); L("glGetActiveUniformBlockiv", GetActiveUniformBlockiv, true); L("glGetActiveUniformBlockName", GetActiveUniformBlockName, true); L("glGetActiveUniformsiv", GetActiveUniformsiv, true); L("glGetUniformIndices", GetUniformIndices, true); L("glUniformBlockBinding", UniformBlockBinding, true); L("glGenVertexArrays", GenVertexArrays, true); L("glDeleteVertexArrays", DeleteVertexArrays, true); L("glBindVertexArray", BindVertexArray, true); L("glIsVertexArray", IsVertexArray, true); L("glCopyBufferSubData", CopyBufferSubData, true); L("glMapBufferRange", MapBufferRange, true); L("glUnmapBuffer", UnmapBuffer, true); L("glGetFragDataLocation", GetFragDataLocation, true); L("glGetInternalformativ", GetInternalformativ, false); L("glDepthRangef", DepthRangef, false); L("glClearDepthf", ClearDepthf, false); L("glDepthRange", DepthRange, false); L("glClearDepth", ClearDepth, false); L("glPrimitiveRestartIndex", PrimitiveRestartIndex, false); return miss; }
};
struct A { std::vector<JsVal>& v; double D(size_t i) const { i += 2; if (i < v.size()) { if (auto* d = std::get_if<double>(&v[i])) return *d; if (auto* b = std::get_if<bool>(&v[i])) return *b; } return 0; } unsigned U(size_t i) const { double d = D(i); return d < 0 ? (unsigned)(int64_t)d : (unsigned)std::min(d, 4294967295.); } int I_(size_t i) const { return (int)(int64_t)D(i); } float Fl(size_t i) const { return (float)D(i); } uint8_t Bo(size_t i) const { return D(i) != 0; } intptr_t Z(size_t i) const { return (intptr_t)D(i); } void* Pt(size_t i) const { return (void*)(uintptr_t)D(i); }
    Bytes By(size_t i) const { i += 2; if (i < v.size()) if (auto* b = std::get_if<Bytes>(&v[i])) return *b; return {}; } bool isB(size_t i) const { return i + 2 < v.size() && std::get_if<Bytes>(&v[i + 2]); } const std::string& S(size_t i) const { static const std::string e; i += 2; if (i < v.size()) if (auto* s = std::get_if<std::string>(&v[i])) return *s; return e; } };
struct WebGl::I {
    std::unique_ptr<GlContext> ctx; Gl g; bool es = true, aa = false, alpha = true, depth = true, stencil = false, preserve = false, flipY = false, premul = false, dirty = true; int ver = 2, w = 1, h = 1, glsl = 0, unpackAlign = 4, unpackRow = 0; WebGl* self = nullptr;
    unsigned draw = 0, drawC = 0, ds = 0, res = 0, tex = 0, vao = 0, bDraw = 0, bRead = 0, err = 0; std::map<uint32_t, void*> syncs; uint32_t nextSync = 1;
    void target() {  // framebuffer que hace de pantalla
        int orb = 0, ot = 0; g.GetIntegerv(0x8CA7, &orb); g.GetIntegerv(0x8069, &ot); if (!draw) { g.GenFramebuffers(1, &draw); g.GenFramebuffers(1, &res); g.GenTextures(1, &tex); g.GenRenderbuffers(1, &ds); if (aa) g.GenRenderbuffers(1, &drawC); } int pb = 0; g.GetIntegerv(0x88EF, &pb); if (pb) g.BindBuffer(0x88EC, 0);
        g.BindTexture(0x0DE1, tex); g.TexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x1908, 0x1401, nullptr); static const int tp[][2] = {{0x2801, 0x2601}, {0x2800, 0x2601}, {0x2802, 0x812F}, {0x2803, 0x812F}}; for (auto& t : tp) g.TexParameteri(0x0DE1, t[0], t[1]); if (pb) g.BindBuffer(0x88EC, pb); int s = 0; if (aa) { g.GetIntegerv(0x8D57, &s); s = std::min(s, 4); }
        g.BindFramebuffer(0x8D40, res); g.FramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex, 0); g.BindRenderbuffer(0x8D41, ds); if (s > 1) g.RenderbufferStorageMultisample(0x8D41, s, 0x88F0, w, h); else g.RenderbufferStorage(0x8D41, 0x88F0, w, h); g.BindFramebuffer(0x8D40, draw);
        if (s > 1) { g.BindRenderbuffer(0x8D41, drawC); g.RenderbufferStorageMultisample(0x8D41, s, 0x8058, w, h); g.FramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, drawC); } else { aa = false; g.FramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex, 0); } if (depth) g.FramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, ds); if (stencil) g.FramebufferRenderbuffer(0x8D40, 0x8D20, 0x8D41, ds);
        clearAll(); g.BindFramebuffer(0x8CA8, bRead ? bRead : draw); g.BindFramebuffer(0x8CA9, bDraw ? bDraw : draw); g.BindRenderbuffer(0x8D41, orb); g.BindTexture(0x0DE1, ot); dirty = true;
    }
    void clearAll() { g.BindFramebuffer(0x8CA9, draw); bool sc = g.IsEnabled(0x0C11); if (sc) g.Disable(0x0C11); int cm[4], dm, sm; g.GetIntegerv(0x0C23, cm); g.GetIntegerv(0x0B72, &dm); g.GetIntegerv(0x0B98, &sm); g.ColorMask(1, 1, 1, 1); g.DepthMask(1); g.StencilMask(~0u); float z[4] = {0, 0, 0, alpha ? 0.f : 1.f}; g.ClearBufferfv(0x1800, 0, z); if (depth && stencil) g.ClearBufferfi(0x84F9, 0, 1, 0); else if (depth) { float o = 1; g.ClearBufferfv(0x1801, 0, &o); } else if (stencil) { int o = 0; g.ClearBufferiv(0x1802, 0, &o); } g.ColorMask(cm[0] != 0, cm[1] != 0, cm[2] != 0, cm[3] != 0); g.DepthMask(dm != 0); g.StencilMask((unsigned)sm); if (sc) g.Enable(0x0C11); g.BindFramebuffer(0x8CA9, bDraw ? bDraw : draw); }
    void resolve() { if (!aa) return; bool sc = g.IsEnabled(0x0C11); if (sc) g.Disable(0x0C11); g.BindFramebuffer(0x8CA8, draw); g.BindFramebuffer(0x8CA9, res); g.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, 0x4000, 0x2600); g.BindFramebuffer(0x8CA8, bRead ? bRead : draw); g.BindFramebuffer(0x8CA9, bDraw ? bDraw : draw); if (sc) g.Enable(0x0C11); }
    void drew() { if (!bDraw) dirty = true; }
    void readFrom(bool on) { if (bRead || !aa) return; if (on) { resolve(); g.BindFramebuffer(0x8CA8, res); } else g.BindFramebuffer(0x8CA8, draw); }  // leer de la pantalla con antialias exige resolver antes
    // OpenGL core no admite formatos sin tamaño de punto flotante ni LUMINANCE.
    void format(unsigned target, int& in, unsigned& fmt, unsigned& ty) {
        if (ty == 0x8D61) ty = 0x140B; if (ver == 1 || in == (int)fmt) { if (ty == 0x1406) in = fmt == 0x1908 ? 0x8814 : fmt == 0x1907 ? 0x8815 : in; else if (ty == 0x140B) in = fmt == 0x1908 ? 0x881A : fmt == 0x1907 ? 0x881B : in; if (fmt == 0x1902 && ver == 1) in = ty == 0x1405 ? 0x81A6 : 0x81A5; if (fmt == 0x84F9 && ver == 1) in = 0x88F0; }
        if (es) return; int k = fmt == 0x1909 ? 1 : fmt == 0x190A ? 2 : fmt == 0x1906 ? 3 : 0; if (!k) { if (in == 0x1908 && ty == 0x1401) in = 0x8058; else if (in == 0x1907 && ty == 0x1401) in = 0x8051; return; } bool fl = ty == 0x1406, hf = ty == 0x140B; in = k == 2 ? (fl ? 0x8230 : hf ? 0x822F : 0x822B) : (fl ? 0x822E : hf ? 0x822D : 0x8229); fmt = k == 2 ? 0x8227 : 0x1903; unsigned tt = target >= 0x8515 && target <= 0x851A ? 0x8513 : target; int R = 0x1903, sw[4] = {k == 3 ? 0 : R, k == 3 ? 0 : R, k == 3 ? 0 : R, k == 1 ? 1 : k == 2 ? 0x1904 : R}; for (int i = 0; i < 4; i++) g.TexParameteri(tt, 0x8E42 + i, sw[i]);
    }
    static int channels(unsigned f) { return f == 0x1908 || f == 0x8D99 ? 4 : f == 0x1907 || f == 0x8D98 ? 3 : f == 0x190A || f == 0x8227 || f == 0x8228 ? 2 : 1; }
    static int texel(unsigned f, unsigned t) { switch (t) { case 0x8363: case 0x8033: case 0x8034: return 2; case 0x84FA: case 0x8368: case 0x8C3B: case 0x8C3E: return 4; case 0x8DAD: return 8; } int b = t == 0x1406 || t == 0x1405 || t == 0x1404 ? 4 : t == 0x1403 || t == 0x1402 || t == 0x140B || t == 0x8D61 ? 2 : 1; return b * channels(f); }
    // Aplica UNPACK_FLIP_Y_WEBGL y UNPACK_PREMULTIPLY_ALPHA_WEBGL a una copia. Devuelve -1 si faltan datos.
    const void* prep(Bytes b, int W, int H, unsigned f, unsigned t, std::string& tmp) { if (!b.data) return nullptr; int tb = texel(f, t); size_t row = (size_t)(unpackRow ? unpackRow : W) * tb; row = (row + unpackAlign - 1) / unpackAlign * unpackAlign; if (W > 0 && H > 0 && b.size < row * (H - 1) + (size_t)W * tb) { err = 0x502; return (const void*)-1; } bool pm = premul && f == 0x1908 && t == 0x1401; if ((!flipY && !pm) || W <= 0 || H <= 0) return b.data; tmp.assign(row * H, 0); for (int y = 0; y < H; y++) { const uint8_t* s = b.data + row * (flipY ? H - 1 - y : y); uint8_t* d = (uint8_t*)&tmp[row * y]; memcpy(d, s, (size_t)W * tb); if (pm) for (int x = 0; x < W; x++, d += 4) for (int k = 0; k < 3; k++) d[k] = (uint8_t)((d[k] * d[3] + 127) / 255); } return tmp.data(); }
    // Imagen o canvas -> píxeles en el formato pedido.
    bool pixels(uint32_t cv, const std::string& src, unsigned& f, unsigned& t, int& W, int& H, std::string& out) {
        auto s = self->image ? self->image(cv, src) : nullptr; if (!s) return false; W = s->w; H = s->h; std::string px((size_t)W * H * 4, 0); s->read(0, 0, W, H, (uint8_t*)px.data()); int n = channels(f); size_t N = (size_t)W * H; if (t == 0x1401 && n == 4) { out.swap(px); return true; }
        auto ch = [&](size_t i, int k) { return (uint8_t)px[i * 4 + (f == 0x1906 || (f == 0x190A && k == 1) ? 3 : k)]; }; if (t == 0x1401) { size_t row = ((size_t)W * n + unpackAlign - 1) / unpackAlign * unpackAlign; out.assign(row * H, 0); for (size_t i = 0; i < N; i++) for (int k = 0; k < n; k++) out[i / W * row + i % W * n + k] = (char)ch(i, k); return true; }
        if (t == 0x1406) { out.resize(N * n * 4); float* o = (float*)out.data(); for (size_t i = 0; i < N; i++) for (int k = 0; k < n; k++) *o++ = ch(i, k) / 255.f; return true; } if (t == 0x140B || t == 0x8D61) { out.resize(N * n * 2); auto* o = (uint16_t*)out.data(); for (size_t i = 0; i < N; i++) for (int k = 0; k < n; k++) { float v = ch(i, k) / 255.f; uint32_t u; memcpy(&u, &v, 4); int e = (int)(u >> 23 & 255) - 112; *o++ = e <= 0 ? 0 : (uint16_t)(e << 10 | (u >> 13 & 1023)); } return true; } f = 0x1908; t = 0x1401; out.swap(px); return true;
    }
    std::string shader(const std::string& src, unsigned type) {
        if (es) return src; static const std::regex v3(R"(^\s*#version\s+300\s+es[^\n]*\n?)"), v1(R"(^\s*#version\s+100[^\n]*\n?)"), ext(R"(#extension[^\n]*)"); std::string head = "#version " + std::to_string(glsl) + " core\n"; std::smatch m; if (std::regex_search(src, m, v3)) return head + "#line 2\n" + std::regex_replace(std::string(m.suffix()), ext, "");
        std::string s = std::regex_replace(std::regex_replace(src, v1, ""), ext, ""); std::string d = "#define texture2D texture\n#define textureCube texture\n#define texture2DLodEXT textureLod\n#define texture2DLod textureLod\n#define textureCubeLodEXT textureLod\n#define texture2DProj textureProj\n#define texture2DGradEXT textureGrad\n#define GL_ES 1\n"; if (type == 0x8B30) d += "#define varying in\n#define gl_FragColor w2n_c0\n#define gl_FragData w2n_out\n#define gl_FragDepthEXT gl_FragDepth\n" + std::string(s.find("gl_FragData") != std::string::npos ? "out vec4 w2n_out[8];\n" : "layout(location=0) out vec4 w2n_c0;\n"); else d += "#define attribute in\n#define varying out\n"; return head + d + "#line 1\n" + s;
    }
};

using I = WebGl::I;
static void restart(I& c, unsigned t) { if (!c.es && c.g.PrimitiveRestartIndex) c.g.PrimitiveRestartIndex(t == 0x1401 ? 0xFFu : t == 0x1403 ? 0xFFFFu : 0xFFFFFFFFu); }  // WebGL 2 siempre corta la primitiva en el índice máximo
struct Fn { const char* name; JsVal (*f)(I&, A); };
static const Fn kFns[] = {
    {"activeTexture", [](I& c, A a) -> JsVal { (void)a; c.g.ActiveTexture(a.U(0)); return {}; }},
    {"attachShader", [](I& c, A a) -> JsVal { (void)a; c.g.AttachShader(a.U(0), a.U(1)); return {}; }},
    {"blendColor", [](I& c, A a) -> JsVal { (void)a; c.g.BlendColor(a.Fl(0), a.Fl(1), a.Fl(2), a.Fl(3)); return {}; }},
    {"blendEquation", [](I& c, A a) -> JsVal { (void)a; c.g.BlendEquation(a.U(0)); return {}; }},
    {"blendEquationSeparate", [](I& c, A a) -> JsVal { (void)a; c.g.BlendEquationSeparate(a.U(0), a.U(1)); return {}; }},
    {"blendFunc", [](I& c, A a) -> JsVal { (void)a; c.g.BlendFunc(a.U(0), a.U(1)); return {}; }},
    {"blendFuncSeparate", [](I& c, A a) -> JsVal { (void)a; c.g.BlendFuncSeparate(a.U(0), a.U(1), a.U(2), a.U(3)); return {}; }},
    {"clearColor", [](I& c, A a) -> JsVal { (void)a; c.g.ClearColor(a.Fl(0), a.Fl(1), a.Fl(2), a.Fl(3)); return {}; }},
    {"clearStencil", [](I& c, A a) -> JsVal { (void)a; c.g.ClearStencil(a.I_(0)); return {}; }},
    {"colorMask", [](I& c, A a) -> JsVal { (void)a; c.g.ColorMask(a.Bo(0), a.Bo(1), a.Bo(2), a.Bo(3)); return {}; }},
    {"cullFace", [](I& c, A a) -> JsVal { (void)a; c.g.CullFace(a.U(0)); return {}; }},
    {"depthFunc", [](I& c, A a) -> JsVal { (void)a; c.g.DepthFunc(a.U(0)); return {}; }},
    {"depthMask", [](I& c, A a) -> JsVal { (void)a; c.g.DepthMask(a.Bo(0)); return {}; }},
    {"detachShader", [](I& c, A a) -> JsVal { (void)a; c.g.DetachShader(a.U(0), a.U(1)); return {}; }},
    {"disableVertexAttribArray", [](I& c, A a) -> JsVal { (void)a; c.g.DisableVertexAttribArray(a.U(0)); return {}; }},
    {"enableVertexAttribArray", [](I& c, A a) -> JsVal { (void)a; c.g.EnableVertexAttribArray(a.U(0)); return {}; }},
    {"finish", [](I& c, A a) -> JsVal { (void)a; c.g.Finish(); return {}; }},
    {"flush", [](I& c, A a) -> JsVal { (void)a; c.g.Flush(); return {}; }},
    {"frontFace", [](I& c, A a) -> JsVal { (void)a; c.g.FrontFace(a.U(0)); return {}; }},
    {"generateMipmap", [](I& c, A a) -> JsVal { (void)a; c.g.GenerateMipmap(a.U(0)); return {}; }},
    {"hint", [](I& c, A a) -> JsVal { (void)a; c.g.Hint(a.U(0), a.U(1)); return {}; }},
    {"lineWidth", [](I& c, A a) -> JsVal { (void)a; c.g.LineWidth(a.Fl(0)); return {}; }},
    {"linkProgram", [](I& c, A a) -> JsVal { (void)a; c.g.LinkProgram(a.U(0)); return {}; }},
    {"polygonOffset", [](I& c, A a) -> JsVal { (void)a; c.g.PolygonOffset(a.Fl(0), a.Fl(1)); return {}; }},
    {"renderbufferStorageMultisample", [](I& c, A a) -> JsVal { (void)a; c.g.RenderbufferStorageMultisample(a.U(0), a.I_(1), a.U(2), a.I_(3), a.I_(4)); return {}; }},
    {"sampleCoverage", [](I& c, A a) -> JsVal { (void)a; c.g.SampleCoverage(a.Fl(0), a.Bo(1)); return {}; }},
    {"scissor", [](I& c, A a) -> JsVal { (void)a; c.g.Scissor(a.I_(0), a.I_(1), a.I_(2), a.I_(3)); return {}; }},
    {"stencilFunc", [](I& c, A a) -> JsVal { (void)a; c.g.StencilFunc(a.U(0), a.I_(1), a.U(2)); return {}; }},
    {"stencilFuncSeparate", [](I& c, A a) -> JsVal { (void)a; c.g.StencilFuncSeparate(a.U(0), a.U(1), a.I_(2), a.U(3)); return {}; }},
    {"stencilMask", [](I& c, A a) -> JsVal { (void)a; c.g.StencilMask(a.U(0)); return {}; }},
    {"stencilMaskSeparate", [](I& c, A a) -> JsVal { (void)a; c.g.StencilMaskSeparate(a.U(0), a.U(1)); return {}; }},
    {"stencilOp", [](I& c, A a) -> JsVal { (void)a; c.g.StencilOp(a.U(0), a.U(1), a.U(2)); return {}; }},
    {"stencilOpSeparate", [](I& c, A a) -> JsVal { (void)a; c.g.StencilOpSeparate(a.U(0), a.U(1), a.U(2), a.U(3)); return {}; }},
    {"texParameterf", [](I& c, A a) -> JsVal { (void)a; c.g.TexParameterf(a.U(0), a.U(1), a.Fl(2)); return {}; }},
    {"texParameteri", [](I& c, A a) -> JsVal { (void)a; c.g.TexParameteri(a.U(0), a.U(1), a.I_(2)); return {}; }},
    {"useProgram", [](I& c, A a) -> JsVal { (void)a; c.g.UseProgram(a.U(0)); return {}; }},
    {"validateProgram", [](I& c, A a) -> JsVal { (void)a; c.g.ValidateProgram(a.U(0)); return {}; }},
    {"viewport", [](I& c, A a) -> JsVal { (void)a; c.g.Viewport(a.I_(0), a.I_(1), a.I_(2), a.I_(3)); return {}; }},
    {"uniform1f", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform1f(a.I_(0), a.Fl(1)); return {}; }},
    {"uniform2f", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform2f(a.I_(0), a.Fl(1), a.Fl(2)); return {}; }},
    {"uniform3f", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform3f(a.I_(0), a.Fl(1), a.Fl(2), a.Fl(3)); return {}; }},
    {"uniform4f", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform4f(a.I_(0), a.Fl(1), a.Fl(2), a.Fl(3), a.Fl(4)); return {}; }},
    {"uniform1i", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform1i(a.I_(0), a.I_(1)); return {}; }},
    {"uniform2i", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform2i(a.I_(0), a.I_(1), a.I_(2)); return {}; }},
    {"uniform3i", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform3i(a.I_(0), a.I_(1), a.I_(2), a.I_(3)); return {}; }},
    {"uniform4i", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform4i(a.I_(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4)); return {}; }},
    {"uniform1ui", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform1ui(a.I_(0), a.U(1)); return {}; }},
    {"uniform2ui", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform2ui(a.I_(0), a.U(1), a.U(2)); return {}; }},
    {"uniform3ui", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform3ui(a.I_(0), a.U(1), a.U(2), a.U(3)); return {}; }},
    {"uniform4ui", [](I& c, A a) -> JsVal { (void)a; c.g.Uniform4ui(a.I_(0), a.U(1), a.U(2), a.U(3), a.U(4)); return {}; }},
    {"copyTexSubImage3D", [](I& c, A a) -> JsVal { (void)a; c.g.CopyTexSubImage3D(a.U(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4), a.I_(5), a.I_(6), a.I_(7), a.I_(8)); return {}; }},
    {"texStorage3D", [](I& c, A a) -> JsVal { (void)a; c.g.TexStorage3D(a.U(0), a.I_(1), a.U(2), a.I_(3), a.I_(4), a.I_(5)); return {}; }},
    {"vertexAttribI4i", [](I& c, A a) -> JsVal { (void)a; c.g.VertexAttribI4i(a.U(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4)); return {}; }},
    {"vertexAttribI4ui", [](I& c, A a) -> JsVal { (void)a; c.g.VertexAttribI4ui(a.U(0), a.U(1), a.U(2), a.U(3), a.U(4)); return {}; }},
    {"vertexAttribDivisor", [](I& c, A a) -> JsVal { (void)a; c.g.VertexAttribDivisor(a.U(0), a.U(1)); return {}; }},
    {"beginQuery", [](I& c, A a) -> JsVal { (void)a; c.g.BeginQuery(a.U(0), a.U(1)); return {}; }},
    {"endQuery", [](I& c, A a) -> JsVal { (void)a; c.g.EndQuery(a.U(0)); return {}; }},
    {"bindSampler", [](I& c, A a) -> JsVal { (void)a; c.g.BindSampler(a.U(0), a.U(1)); return {}; }},
    {"samplerParameteri", [](I& c, A a) -> JsVal { (void)a; c.g.SamplerParameteri(a.U(0), a.U(1), a.I_(2)); return {}; }},
    {"samplerParameterf", [](I& c, A a) -> JsVal { (void)a; c.g.SamplerParameterf(a.U(0), a.U(1), a.Fl(2)); return {}; }},
    {"bindTransformFeedback", [](I& c, A a) -> JsVal { (void)a; c.g.BindTransformFeedback(a.U(0), a.U(1)); return {}; }},
    {"beginTransformFeedback", [](I& c, A a) -> JsVal { (void)a; c.g.BeginTransformFeedback(a.U(0)); return {}; }},
    {"endTransformFeedback", [](I& c, A a) -> JsVal { (void)a; c.g.EndTransformFeedback(); return {}; }},
    {"pauseTransformFeedback", [](I& c, A a) -> JsVal { (void)a; c.g.PauseTransformFeedback(); return {}; }},
    {"resumeTransformFeedback", [](I& c, A a) -> JsVal { (void)a; c.g.ResumeTransformFeedback(); return {}; }},
    {"bindBufferBase", [](I& c, A a) -> JsVal { (void)a; c.g.BindBufferBase(a.U(0), a.U(1), a.U(2)); return {}; }},
    {"bindBufferRange", [](I& c, A a) -> JsVal { (void)a; c.g.BindBufferRange(a.U(0), a.U(1), a.U(2), a.Z(3), a.Z(4)); return {}; }},
    {"uniformBlockBinding", [](I& c, A a) -> JsVal { (void)a; c.g.UniformBlockBinding(a.U(0), a.U(1), a.U(2)); return {}; }},
    {"copyBufferSubData", [](I& c, A a) -> JsVal { (void)a; c.g.CopyBufferSubData(a.U(0), a.U(1), a.Z(2), a.Z(3), a.Z(4)); return {}; }},
    {"framebufferTextureLayer", [](I& c, A a) -> JsVal { (void)a; c.g.FramebufferTextureLayer(a.U(0), a.U(1), a.U(2), a.I_(3), a.I_(4)); return {}; }},
    {"clearBufferfi", [](I& c, A a) -> JsVal { (void)a; c.g.ClearBufferfi(a.U(0), a.I_(1), a.Fl(2), a.I_(3)); return {}; }},
    {"vertexAttribIPointer", [](I& c, A a) -> JsVal { (void)a; c.g.VertexAttribIPointer(a.U(0), a.I_(1), a.U(2), a.I_(3), a.Pt(4)); return {}; }},
    {"createBuffer", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenBuffers) c.g.GenBuffers(1, &v); return (double)v; }},
    {"deleteBuffer", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteBuffers(1, &v); return {}; }},
    {"createFramebuffer", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenFramebuffers) c.g.GenFramebuffers(1, &v); return (double)v; }},
    {"createRenderbuffer", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenRenderbuffers) c.g.GenRenderbuffers(1, &v); return (double)v; }},
    {"deleteRenderbuffer", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteRenderbuffers(1, &v); return {}; }},
    {"createTexture", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenTextures) c.g.GenTextures(1, &v); return (double)v; }},
    {"deleteTexture", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteTextures(1, &v); return {}; }},
    {"createQuery", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenQueries) c.g.GenQueries(1, &v); return (double)v; }},
    {"deleteQuery", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteQueries(1, &v); return {}; }},
    {"createSampler", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenSamplers) c.g.GenSamplers(1, &v); return (double)v; }},
    {"deleteSampler", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteSamplers(1, &v); return {}; }},
    {"createTransformFeedback", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenTransformFeedbacks) c.g.GenTransformFeedbacks(1, &v); return (double)v; }},
    {"deleteTransformFeedback", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) c.g.DeleteTransformFeedbacks(1, &v); return {}; }},
    {"createVertexArray", [](I& c, A) -> JsVal { unsigned v = 0; if (c.g.GenVertexArrays) c.g.GenVertexArrays(1, &v); return (double)v; }},
    {"isBuffer", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsBuffer(a.U(0)); }},
    {"isFramebuffer", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsFramebuffer(a.U(0)); }},
    {"isProgram", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsProgram(a.U(0)); }},
    {"isRenderbuffer", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsRenderbuffer(a.U(0)); }},
    {"isShader", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsShader(a.U(0)); }},
    {"isTexture", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsTexture(a.U(0)); }},
    {"isVertexArray", [](I& c, A a) -> JsVal { return a.U(0) && c.g.IsVertexArray(a.U(0)); }},
    {"uniform1fv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform1fv(a.I_(0), (int)(b.size / 4), (float*)b.data); return {}; }},
    {"uniform2fv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform2fv(a.I_(0), (int)(b.size / 8), (float*)b.data); return {}; }},
    {"uniform3fv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform3fv(a.I_(0), (int)(b.size / 12), (float*)b.data); return {}; }},
    {"uniform4fv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform4fv(a.I_(0), (int)(b.size / 16), (float*)b.data); return {}; }},
    {"uniform1iv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform1iv(a.I_(0), (int)(b.size / 4), (int*)b.data); return {}; }},
    {"uniform2iv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform2iv(a.I_(0), (int)(b.size / 8), (int*)b.data); return {}; }},
    {"uniform3iv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform3iv(a.I_(0), (int)(b.size / 12), (int*)b.data); return {}; }},
    {"uniform4iv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform4iv(a.I_(0), (int)(b.size / 16), (int*)b.data); return {}; }},
    {"uniform1uiv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform1uiv(a.I_(0), (int)(b.size / 4), (unsigned*)b.data); return {}; }},
    {"uniform2uiv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform2uiv(a.I_(0), (int)(b.size / 8), (unsigned*)b.data); return {}; }},
    {"uniform3uiv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform3uiv(a.I_(0), (int)(b.size / 12), (unsigned*)b.data); return {}; }},
    {"uniform4uiv", [](I& c, A a) -> JsVal { auto b = a.By(1); if (a.I_(0) >= 0) c.g.Uniform4uiv(a.I_(0), (int)(b.size / 16), (unsigned*)b.data); return {}; }},
    {"uniformMatrix2fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix2fv(a.I_(0), (int)(b.size / 16), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix3fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix3fv(a.I_(0), (int)(b.size / 36), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix4fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix4fv(a.I_(0), (int)(b.size / 64), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix2x3fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix2x3fv(a.I_(0), (int)(b.size / 24), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix3x2fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix3x2fv(a.I_(0), (int)(b.size / 24), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix2x4fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix2x4fv(a.I_(0), (int)(b.size / 32), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix4x2fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix4x2fv(a.I_(0), (int)(b.size / 32), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix3x4fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix3x4fv(a.I_(0), (int)(b.size / 48), a.Bo(1), (float*)b.data); return {}; }},
    {"uniformMatrix4x3fv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (a.I_(0) >= 0) c.g.UniformMatrix4x3fv(a.I_(0), (int)(b.size / 48), a.Bo(1), (float*)b.data); return {}; }},
    {"clearBufferfv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (b.size >= 4) c.g.ClearBufferfv(a.U(0), a.I_(1), (float*)b.data); c.drew(); return {}; }},
    {"clearBufferiv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (b.size >= 4) c.g.ClearBufferiv(a.U(0), a.I_(1), (int*)b.data); c.drew(); return {}; }},
    {"clearBufferuiv", [](I& c, A a) -> JsVal { auto b = a.By(2); if (b.size >= 4) c.g.ClearBufferuiv(a.U(0), a.I_(1), (unsigned*)b.data); c.drew(); return {}; }},
    {"bindBuffer", [](I& c, A a) -> JsVal { c.g.BindBuffer(a.U(0), a.U(1)); return {}; }}, {"bindRenderbuffer", [](I& c, A a) -> JsVal { c.g.BindRenderbuffer(a.U(0), a.U(1)); return {}; }}, {"bindTexture", [](I& c, A a) -> JsVal { c.g.BindTexture(a.U(0), a.U(1)); return {}; }}, {"bindVertexArray", [](I& c, A a) -> JsVal { c.g.BindVertexArray(a.U(0) ? a.U(0) : c.vao); return {}; }},
    {"deleteVertexArray", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (v) { int cur = 0; c.g.GetIntegerv(0x85B5, &cur); c.g.DeleteVertexArrays(1, &v); if (cur == (int)v) c.g.BindVertexArray(c.vao); } return {}; }},
    {"deleteFramebuffer", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (!v) return {}; if (c.bDraw == v) { c.bDraw = 0; c.g.BindFramebuffer(0x8CA9, c.draw); } if (c.bRead == v) { c.bRead = 0; c.g.BindFramebuffer(0x8CA8, c.draw); } c.g.DeleteFramebuffers(1, &v); return {}; }},
    {"bindFramebuffer", [](I& c, A a) -> JsVal { unsigned t = a.U(0), v = a.U(1); if (t != 0x8CA8) { c.bDraw = v; c.g.BindFramebuffer(0x8CA9, v ? v : c.draw); } if (t != 0x8CA9) { c.bRead = v; c.g.BindFramebuffer(0x8CA8, v ? v : c.draw); } return {}; }},
    {"bindAttribLocation", [](I& c, A a) -> JsVal { c.g.BindAttribLocation(a.U(0), a.U(1), a.S(2).c_str()); return {}; }},
    {"bufferData", [](I& c, A a) -> JsVal { if (a.isB(1)) { auto b = a.By(1); size_t sz = a.v.size() > 6 ? (size_t)a.Z(4) : 0, off = a.v.size() > 5 ? (size_t)a.Z(3) : 0; off = std::min(off, b.size); size_t n = sz ? std::min(sz, b.size - off) : b.size - off; c.g.BufferData(a.U(0), (intptr_t)n, b.data ? b.data + off : (void*)"", a.U(2)); } else c.g.BufferData(a.U(0), a.Z(1), nullptr, a.U(2)); return {}; }},
    {"bufferSubData", [](I& c, A a) -> JsVal { auto b = a.By(2); size_t off = std::min((size_t)a.Z(3), b.size), n = a.Z(4) ? std::min((size_t)a.Z(4), b.size - off) : b.size - off; if (n) c.g.BufferSubData(a.U(0), a.Z(1), (intptr_t)n, b.data + off); return {}; }},
    {"getBufferSubData", [](I& c, A a) -> JsVal { auto b = a.By(2); if (!b.size) return {}; void* p = c.g.MapBufferRange(a.U(0), a.Z(1), (intptr_t)b.size, 1); if (p) { memcpy(b.data, p, b.size); c.g.UnmapBuffer(a.U(0)); } return {}; }},
    {"checkFramebufferStatus", [](I& c, A a) -> JsVal { return (double)c.g.CheckFramebufferStatus(a.U(0)); }}, {"clear", [](I& c, A a) -> JsVal { c.g.Clear(a.U(0)); c.drew(); return {}; }},
    {"clearDepth", [](I& c, A a) -> JsVal { if (c.g.ClearDepthf) c.g.ClearDepthf(a.Fl(0)); else c.g.ClearDepth(a.D(0)); return {}; }}, {"depthRange", [](I& c, A a) -> JsVal { if (c.g.DepthRangef) c.g.DepthRangef(a.Fl(0), a.Fl(1)); else c.g.DepthRange(a.D(0), a.D(1)); return {}; }},
    {"compileShader", [](I& c, A a) -> JsVal { c.g.CompileShader(a.U(0)); return {}; }}, {"createProgram", [](I& c, A) -> JsVal { return (double)c.g.CreateProgram(); }}, {"createShader", [](I& c, A a) -> JsVal { return (double)c.g.CreateShader(a.U(0)); }}, {"deleteProgram", [](I& c, A a) -> JsVal { if (a.U(0)) c.g.DeleteProgram(a.U(0)); return {}; }}, {"deleteShader", [](I& c, A a) -> JsVal { if (a.U(0)) c.g.DeleteShader(a.U(0)); return {}; }},
    {"enable", [](I& c, A a) -> JsVal { c.g.Enable(a.U(0)); return {}; }}, {"disable", [](I& c, A a) -> JsVal { c.g.Disable(a.U(0)); return {}; }}, {"isEnabled", [](I& c, A a) -> JsVal { return (bool)c.g.IsEnabled(a.U(0)); }},
    {"drawArrays", [](I& c, A a) -> JsVal { c.g.DrawArrays(a.U(0), a.I_(1), a.I_(2)); c.drew(); return {}; }}, {"drawArraysInstanced", [](I& c, A a) -> JsVal { c.g.DrawArraysInstanced(a.U(0), a.I_(1), a.I_(2), a.I_(3)); c.drew(); return {}; }},
    {"drawElements", [](I& c, A a) -> JsVal { restart(c, a.U(2)); c.g.DrawElements(a.U(0), a.I_(1), a.U(2), a.Pt(3)); c.drew(); return {}; }}, {"drawElementsInstanced", [](I& c, A a) -> JsVal { restart(c, a.U(2)); c.g.DrawElementsInstanced(a.U(0), a.I_(1), a.U(2), a.Pt(3), a.I_(4)); c.drew(); return {}; }}, {"drawRangeElements", [](I& c, A a) -> JsVal { restart(c, a.U(4)); c.g.DrawRangeElements(a.U(0), a.U(1), a.U(2), a.I_(3), a.U(4), a.Pt(5)); c.drew(); return {}; }},
    {"framebufferRenderbuffer", [](I& c, A a) -> JsVal { c.g.FramebufferRenderbuffer(a.U(0), a.U(1), a.U(2), a.U(3)); return {}; }}, {"framebufferTexture2D", [](I& c, A a) -> JsVal { c.g.FramebufferTexture2D(a.U(0), a.U(1), a.U(2), a.U(3), a.I_(4)); return {}; }},
    {"getActiveAttrib", [](I& c, A a) -> JsVal { char n[256] = {}; int l = 0, s = 0; unsigned t = 0; c.g.GetActiveAttrib(a.U(0), a.U(1), 255, &l, &s, &t, n); return l ? JsVal(std::to_string(s) + "," + std::to_string(t) + "," + n) : JsVal(); }}, {"getActiveUniform", [](I& c, A a) -> JsVal { char n[256] = {}; int l = 0, s = 0; unsigned t = 0; c.g.GetActiveUniform(a.U(0), a.U(1), 255, &l, &s, &t, n); return l ? JsVal(std::to_string(s) + "," + std::to_string(t) + "," + n) : JsVal(); }},
    {"getAttribLocation", [](I& c, A a) -> JsVal { return (double)c.g.GetAttribLocation(a.U(0), a.S(1).c_str()); }}, {"getUniformLocation", [](I& c, A a) -> JsVal { return (double)c.g.GetUniformLocation(a.U(0), a.S(1).c_str()); }}, {"getFragDataLocation", [](I& c, A a) -> JsVal { return (double)c.g.GetFragDataLocation(a.U(0), a.S(1).c_str()); }},
    {"getBufferParameter", [](I& c, A a) -> JsVal { int v = 0; c.g.GetBufferParameteriv(a.U(0), a.U(1), &v); return (double)v; }}, {"getRenderbufferParameter", [](I& c, A a) -> JsVal { int v = 0; c.g.GetRenderbufferParameteriv(a.U(0), a.U(1), &v); return (double)v; }}, {"getTexParameter", [](I& c, A a) -> JsVal { float v = 0; c.g.GetTexParameterfv(a.U(0), a.U(1), &v); return (double)v; }},
    {"getError", [](I& c, A) -> JsVal { unsigned e = c.err ? c.err : c.g.GetError(); c.err = 0; return (double)e; }},
    {"getProgramParameter", [](I& c, A a) -> JsVal { int v = 0; c.g.GetProgramiv(a.U(0), a.U(1), &v); unsigned p = a.U(1); return p == 0x8B80 || p == 0x8B82 || p == 0x8B83 ? JsVal(v != 0) : JsVal((double)v); }}, {"getShaderParameter", [](I& c, A a) -> JsVal { int v = 0; c.g.GetShaderiv(a.U(0), a.U(1), &v); unsigned p = a.U(1); return p == 0x8B80 || p == 0x8B81 ? JsVal(v != 0) : JsVal((double)v); }},
    {"getProgramInfoLog", [](I& c, A a) -> JsVal { int n = 0; c.g.GetProgramiv(a.U(0), 0x8B84, &n); std::string s(std::max(1, n), 0); int l = 0; c.g.GetProgramInfoLog(a.U(0), (int)s.size(), &l, s.data()); s.resize(l); return s; }}, {"getShaderInfoLog", [](I& c, A a) -> JsVal { int n = 0; c.g.GetShaderiv(a.U(0), 0x8B84, &n); std::string s(std::max(1, n), 0); int l = 0; c.g.GetShaderInfoLog(a.U(0), (int)s.size(), &l, s.data()); s.resize(l); return s; }},
    {"getInteger", [](I& c, A a) -> JsVal { int v[16] = {}; unsigned p = a.U(0); if (!c.es && p == 0x8DFB) { c.g.GetIntegerv(0x8B4A, v); return (double)(v[0] / 4); } if (!c.es && p == 0x8DFD) { c.g.GetIntegerv(0x8B49, v); return (double)(v[0] / 4); } if (!c.es && p == 0x8DFC) { c.g.GetIntegerv(0x8B4B, v); return (double)(v[0] / 4); } c.g.GetIntegerv(p, v); int n = a.I_(1); if (n <= 1) return (double)v[0]; return Bytes(std::string((char*)v, n * 4)); }}, {"getFloat", [](I& c, A a) -> JsVal { float v[16] = {}; c.g.GetFloatv(a.U(0), v); int n = a.I_(1); if (n <= 1) return (double)v[0]; return Bytes(std::string((char*)v, n * 4)); }}, {"getString", [](I& c, A a) -> JsVal { auto* s = c.g.GetString(a.U(0)); return std::string(s ? s : ""); }},
    {"getExtensions", [](I& c, A) -> JsVal { std::string r; int n = 0; c.g.GetIntegerv(0x821D, &n); if (c.g.GetStringi) for (int i = 0; i < n; i++) if (auto* s = c.g.GetStringi(0x1F03, i)) r += std::string(s) + " "; return r; }}, {"isES", [](I& c, A) -> JsVal { return c.es; }},
    {"getVertexAttrib", [](I& c, A a) -> JsVal { if (a.U(1) == 0x8626) { float f[4] = {}; c.g.GetVertexAttribfv(a.U(0), a.U(1), f); return Bytes(std::string((char*)f, 16)); } int v = 0; c.g.GetVertexAttribiv(a.U(0), a.U(1), &v); return (double)v; }},
    {"getUniform", [](I& c, A a) -> JsVal { if (a.I_(2)) { int v[4] = {}; c.g.GetUniformiv(a.U(0), a.I_(1), v); return Bytes(std::string((char*)v, 16)); } float v[16] = {}; c.g.GetUniformfv(a.U(0), a.I_(1), v); return Bytes(std::string((char*)v, 64)); }},
    {"pixelStorei", [](I& c, A a) -> JsVal { unsigned p = a.U(0); int v = a.I_(1); if (p == 0x9240) c.flipY = v; else if (p == 0x9241) c.premul = v; else if (p == 0x9243) {} else { if (p == 0x0CF5) c.unpackAlign = v; if (p == 0x0CF2) c.unpackRow = v; c.g.PixelStorei(p, v); } return {}; }},
    {"readPixels", [](I& c, A a) -> JsVal { c.readFrom(true); if (a.isB(6)) { auto b = a.By(6); int W = a.I_(2), H = a.I_(3); unsigned f = a.U(4), t = a.U(5); if (W > 0 && H > 0 && b.size >= (size_t)W * H * I::texel(f, t)) c.g.ReadPixels(a.I_(0), a.I_(1), W, H, f, t, b.data); else c.err = 0x502; } else c.g.ReadPixels(a.I_(0), a.I_(1), a.I_(2), a.I_(3), a.U(4), a.U(5), a.Pt(6)); c.readFrom(false); return {}; }},
    {"renderbufferStorage", [](I& c, A a) -> JsVal { unsigned f = a.U(1); if (f == 0x84F9) f = 0x88F0; if (!c.es && f == 0x81A5 && c.ver == 1) f = 0x81A6; c.g.RenderbufferStorage(a.U(0), f, a.I_(2), a.I_(3)); return {}; }},
    {"shaderSource", [](I& c, A a) -> JsVal { int t = 0; c.g.GetShaderiv(a.U(0), 0x8B4F, &t); std::string s = c.shader(a.S(1), t); const char* p = s.c_str(); int n = (int)s.size(); c.g.ShaderSource(a.U(0), 1, &p, &n); return {}; }},
    {"texStorage2D", [](I& c, A a) -> JsVal { unsigned t = a.U(0), f = a.U(2); int n = a.I_(1), W = a.I_(3), H = a.I_(4); if (c.g.TexStorage2D) { c.g.TexStorage2D(t, n, f, W, H); return {}; } bool d = f == 0x81A5 || f == 0x81A6 || f == 0x8CAC, ds = f == 0x88F0 || f == 0x8CAD, in = f >= 0x8D70 && f <= 0x8D8F; unsigned fm = d ? 0x1902 : ds ? 0x84F9 : in ? 0x8D99 : 0x1908, ty = d ? 0x1406 : ds ? 0x84FA : in ? 0x1401 : 0x1401; for (int l = 0; l < n; l++) { for (unsigned q = t == 0x8513 ? 0x8515 : t; q <= (t == 0x8513 ? 0x851Au : t); q++) c.g.TexImage2D(q, l, (int)f, W, H, 0, fm, ty, nullptr); W = std::max(1, W / 2); H = std::max(1, H / 2); } c.g.TexParameteri(t, 0x813D, n - 1); return {}; }}, {"copyTexSubImage2D", [](I& c, A a) -> JsVal { c.readFrom(true); c.g.CopyTexSubImage2D(a.U(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4), a.I_(5), a.I_(6), a.I_(7)); c.readFrom(false); return {}; }},
    {"texImage2D", [](I& c, A a) -> JsVal { int in = a.I_(2); unsigned f = a.U(6), t = a.U(7); int W = a.I_(3), H = a.I_(4); std::string tmp; const void* p = a.isB(8) ? c.prep(a.By(8), W, H, f, t, tmp) : a.v.size() > 10 ? a.Pt(8) : nullptr; if (p == (void*)-1) return {}; c.format(a.U(0), in, f, t); c.g.TexImage2D(a.U(0), a.I_(1), in, W, H, 0, f, t, p); return {}; }},
    {"texImageSrc", [](I& c, A a) -> JsVal { unsigned f = a.U(3), t = a.U(4); int W, H; std::string px, tmp; if (!c.pixels(a.U(5), a.S(6), f, t, W, H, px)) return false; int r = c.unpackRow; c.unpackRow = 0; if (r) c.g.PixelStorei(0x0CF2, 0); const void* p = c.prep(Bytes((uint8_t*)px.data(), px.size()), W, H, f, t, tmp); int in = a.I_(2); if (a.I_(7) < 0) { c.format(a.U(0), in, f, t); c.g.TexImage2D(a.U(0), a.I_(1), in, W, H, 0, f, t, p); } else { int k = in; unsigned ff = f, tt = t; c.format(a.U(0), k, ff, tt); c.g.TexSubImage2D(a.U(0), a.I_(1), a.I_(7), a.I_(8), W, H, ff, tt, p); } if (r) c.g.PixelStorei(0x0CF2, r); c.unpackRow = r; return true; }},
    {"texSubImage2D", [](I& c, A a) -> JsVal { unsigned f = a.U(6), t = a.U(7); int in = 0, W = a.I_(4), H = a.I_(5); std::string tmp; const void* p = a.isB(8) ? c.prep(a.By(8), W, H, f, t, tmp) : a.Pt(8); if (p == (void*)-1) return {}; c.format(a.U(0), in, f, t); c.g.TexSubImage2D(a.U(0), a.I_(1), a.I_(2), a.I_(3), W, H, f, t, p); return {}; }},
    {"texImage3D", [](I& c, A a) -> JsVal { int in = a.I_(2); unsigned f = a.U(7), t = a.U(8); auto b = a.By(9); if (b.data && b.size < (size_t)a.I_(3) * a.I_(4) * a.I_(5) * I::texel(f, t)) { c.err = 0x502; return {}; } c.g.TexImage3D(a.U(0), a.I_(1), in, a.I_(3), a.I_(4), a.I_(5), 0, f, t, a.isB(9) ? b.data : a.Pt(9)); return {}; }},
    {"texSubImage3D", [](I& c, A a) -> JsVal { unsigned f = a.U(8), t = a.U(9); auto b = a.By(10); if (a.isB(10) && b.size < (size_t)a.I_(5) * a.I_(6) * a.I_(7) * I::texel(f, t)) { c.err = 0x502; return {}; } c.g.TexSubImage3D(a.U(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4), a.I_(5), a.I_(6), a.I_(7), f, t, a.isB(10) ? b.data : a.Pt(10)); return {}; }},
    {"copyTexImage2D", [](I& c, A a) -> JsVal { c.readFrom(true); c.g.CopyTexImage2D(a.U(0), a.I_(1), a.U(2), a.I_(3), a.I_(4), a.I_(5), a.I_(6), 0); c.readFrom(false); return {}; }}, {"blitFramebuffer", [](I& c, A a) -> JsVal { c.readFrom(true); c.g.BlitFramebuffer(a.I_(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4), a.I_(5), a.I_(6), a.I_(7), a.U(8), a.U(9)); c.readFrom(false); c.drew(); return {}; }},
    {"compressedTexImage2D", [](I& c, A a) -> JsVal { auto b = a.By(6); c.g.CompressedTexImage2D(a.U(0), a.I_(1), a.U(2), a.I_(3), a.I_(4), 0, (int)b.size, b.data); return {}; }}, {"compressedTexSubImage2D", [](I& c, A a) -> JsVal { auto b = a.By(7); c.g.CompressedTexSubImage2D(a.U(0), a.I_(1), a.I_(2), a.I_(3), a.I_(4), a.I_(5), a.U(6), (int)b.size, b.data); return {}; }}, {"compressedTexImage3D", [](I& c, A a) -> JsVal { auto b = a.By(7); c.g.CompressedTexImage3D(a.U(0), a.I_(1), a.U(2), a.I_(3), a.I_(4), a.I_(5), 0, (int)b.size, b.data); return {}; }},
    {"vertexAttribPointer", [](I& c, A a) -> JsVal { c.g.VertexAttribPointer(a.U(0), a.I_(1), a.U(2) == 0x8D61 ? 0x140B : a.U(2), a.Bo(3), a.I_(4), a.Pt(5)); return {}; }}, {"vertexAttrib4", [](I& c, A a) -> JsVal { c.g.VertexAttrib4f(a.U(0), a.Fl(1), a.Fl(2), a.Fl(3), a.Fl(4)); return {}; }},
    {"drawBuffers", [](I& c, A a) -> JsVal { auto b = a.By(0); std::vector<unsigned> v(b.size / 4); if (b.size) memcpy(v.data(), b.data, v.size() * 4); if (!c.bDraw) for (auto& x : v) if (x == 0x0405) x = 0x8CE0; c.g.DrawBuffers((int)v.size(), v.data()); return {}; }}, {"readBuffer", [](I& c, A a) -> JsVal { unsigned v = a.U(0); if (!c.bRead && v == 0x0405) v = 0x8CE0; c.g.ReadBuffer(v); return {}; }}, {"invalidateFramebuffer", [](I&, A) -> JsVal { return {}; }},
    {"getQueryParameter", [](I& c, A a) -> JsVal { unsigned v = 0; c.g.GetQueryObjectuiv(a.U(0), a.U(1), &v); return a.U(1) == 0x8867 ? JsVal(v != 0) : JsVal((double)v); }}, {"fenceSync", [](I& c, A a) -> JsVal { void* s = c.g.FenceSync(a.U(0), a.U(1)); if (!s) return {}; c.syncs[c.nextSync] = s; return (double)c.nextSync++; }}, {"deleteSync", [](I& c, A a) -> JsVal { auto i = c.syncs.find(a.U(0)); if (i != c.syncs.end()) { c.g.DeleteSync(i->second); c.syncs.erase(i); } return {}; }}, {"clientWaitSync", [](I& c, A a) -> JsVal { auto i = c.syncs.find(a.U(0)); return i == c.syncs.end() ? (double)0x911D : (double)c.g.ClientWaitSync(i->second, a.U(1), (uint64_t)a.D(2)); }}, {"waitSync", [](I& c, A a) -> JsVal { auto i = c.syncs.find(a.U(0)); if (i != c.syncs.end()) c.g.WaitSync(i->second, 0, ~0ull); return {}; }},
    {"transformFeedbackVaryings", [](I& c, A a) -> JsVal { std::vector<std::string> n; std::string s = a.S(1); size_t i = 0; while (i < s.size()) { size_t j = s.find('\n', i); if (j == std::string::npos) j = s.size(); n.push_back(s.substr(i, j - i)); i = j + 1; } std::vector<const char*> p; for (auto& x : n) p.push_back(x.c_str()); c.g.TransformFeedbackVaryings(a.U(0), (int)p.size(), p.data(), a.U(2)); return {}; }},
    {"getUniformBlockIndex", [](I& c, A a) -> JsVal { return (double)c.g.GetUniformBlockIndex(a.U(0), a.S(1).c_str()); }}, {"getActiveUniformBlockParameter", [](I& c, A a) -> JsVal { int v = 0; if (a.U(2) == 0x8A43) { c.g.GetActiveUniformBlockiv(a.U(0), a.U(1), 0x8A42, &v); std::vector<int> r(std::max(1, v)); c.g.GetActiveUniformBlockiv(a.U(0), a.U(1), 0x8A43, r.data()); return Bytes(std::string((char*)r.data(), v * 4)); } c.g.GetActiveUniformBlockiv(a.U(0), a.U(1), a.U(2), &v); return (double)v; }}, {"getActiveUniformBlockName", [](I& c, A a) -> JsVal { char n[256] = {}; int l = 0; c.g.GetActiveUniformBlockName(a.U(0), a.U(1), 255, &l, n); return std::string(n, l); }},
    {"getUniformIndices", [](I& c, A a) -> JsVal { std::vector<std::string> n; std::string s = a.S(1); size_t i = 0; while (i < s.size()) { size_t j = s.find('\n', i); if (j == std::string::npos) j = s.size(); n.push_back(s.substr(i, j - i)); i = j + 1; } std::vector<const char*> p; for (auto& x : n) p.push_back(x.c_str()); std::vector<unsigned> r(p.size() + 1); c.g.GetUniformIndices(a.U(0), (int)p.size(), p.data(), r.data()); return Bytes(std::string((char*)r.data(), p.size() * 4)); }}, {"getActiveUniforms", [](I& c, A a) -> JsVal { auto b = a.By(1); std::vector<int> r(b.size / 4 + 1); c.g.GetActiveUniformsiv(a.U(0), (int)(b.size / 4), (unsigned*)b.data, a.U(2), r.data()); return Bytes(std::string((char*)r.data(), b.size)); }}, {"getSamples", [](I& c, A a) -> JsVal { int v[16] = {}, n = 0; if (c.g.GetInternalformativ) { c.g.GetInternalformativ(a.U(0), a.U(1), 0x9380, 1, &n); n = std::clamp(n, 0, 16); c.g.GetInternalformativ(a.U(0), a.U(1), 0x80A9, n, v); } else { c.g.GetIntegerv(0x8D57, v); n = 1; } return Bytes(std::string((char*)v, n * 4)); }},
};
WebGl::WebGl() = default; WebGl::~WebGl() { if (p && p->ctx) p->ctx->current(); }
std::string WebGl::table() { std::string r; for (auto& f : kFns) r += (r.empty() ? "" : ",") + std::string(f.name); return r; }
std::unique_ptr<WebGl> WebGl::create(std::unique_ptr<GlContext> c, int ver, int w, int h, bool alpha, bool depth, bool stencil, bool aa, bool keep, std::string& err) {
    if (!c || !c->current()) { err = "esta plataforma no pudo crear un contexto de OpenGL"; return nullptr; } std::unique_ptr<WebGl> r(new WebGl); r->p = std::make_unique<I>(); I& i = *r->p; i.self = r.get(); i.es = c->es(); i.ctx = std::move(c); std::string miss = i.g.load(*i.ctx); if (!miss.empty()) { err = "faltan funciones de OpenGL: " + miss.substr(0, 200); return nullptr; }
    i.ver = ver; i.w = std::max(1, w); i.h = std::max(1, h); i.alpha = alpha; i.depth = depth; i.stencil = stencil; i.aa = aa; i.preserve = keep; int M = 0, m = 0; i.g.GetIntegerv(0x821B, &M); i.g.GetIntegerv(0x821C, &m); i.glsl = M * 100 + m * 10; if (i.es ? M < 3 : i.glsl < 330) { err = "hace falta OpenGL ES 3.0 u OpenGL 3.3"; return nullptr; } i.glsl = std::min(i.glsl, 410);
    if (!i.es) { i.g.Enable(0x8642); i.g.Enable(0x884F); i.g.Enable(0x8F9D); } i.g.GenVertexArrays(1, &i.vao); i.g.BindVertexArray(i.vao); i.target(); i.g.Viewport(0, 0, i.w, i.h); i.g.Scissor(0, 0, i.w, i.h); while (i.g.GetError()) {} return r;
}
JsVal WebGl::call(int fn, std::vector<JsVal>& a) { if (fn < 0 || fn >= (int)(sizeof kFns / sizeof *kFns)) throw std::runtime_error("función de WebGL desconocida"); if (!p->ctx->current()) return {}; return kFns[fn].f(*p, A{a}); }
int WebGl::width() const { return p->w; } int WebGl::height() const { return p->h; } bool WebGl::dirty() const { return p->dirty; }
void WebGl::resize(int w, int h) { if (!p->ctx->current()) return; p->w = std::max(1, w); p->h = std::max(1, h); p->target(); }
void WebGl::readAll(uint8_t* o) { I& i = *p; if (!i.ctx->current()) return; i.resolve(); int al = 4, pb = 0; i.g.GetIntegerv(0x0D05, &al); i.g.GetIntegerv(0x88ED, &pb); if (pb) i.g.BindBuffer(0x88EB, 0); i.g.PixelStorei(0x0D05, 4); i.g.BindFramebuffer(0x8CA8, i.aa ? i.res : i.draw); std::string t((size_t)i.w * i.h * 4, 0); i.g.ReadPixels(0, 0, i.w, i.h, 0x1908, 0x1401, t.data()); i.g.BindFramebuffer(0x8CA8, i.bRead ? i.bRead : i.draw); i.g.PixelStorei(0x0D05, al); if (pb) i.g.BindBuffer(0x88EB, pb); size_t row = (size_t)i.w * 4; for (int y = 0; y < i.h; y++) { uint8_t* d = o + row * y; memcpy(d, &t[row * (i.h - 1 - y)], row); if (!i.alpha) for (int x = 0; x < i.w; x++) d[x * 4 + 3] = 255; else for (int x = 0; x < i.w; x++) if (int al8 = d[x * 4 + 3]; al8 && al8 < 255) for (int k = 0; k < 3; k++) d[x * 4 + k] = (uint8_t)std::min(255, d[x * 4 + k] * 255 / al8); } }  // WebGL entrega color premultiplicado
void WebGl::present(ViewId v, const std::function<std::shared_ptr<Surface2D>()>& fb, bool visible) {
    I& i = *p; if (!i.dirty || !i.ctx->current()) return; i.dirty = false; if (visible) { i.resolve(); if (!i.ctx->present(v, i.tex, i.w, i.h, !i.alpha)) if (auto s = fb()) { std::string px((size_t)i.w * i.h * 4, 0); readAll((uint8_t*)px.data()); s->write(0, 0, i.w, i.h, (const uint8_t*)px.data()); } } i.ctx->current(); if (!i.preserve) i.clearAll();
}
}  // namespace w2n
