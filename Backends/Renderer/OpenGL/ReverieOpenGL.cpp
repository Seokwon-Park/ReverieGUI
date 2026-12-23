#include "ReverieOpenGL.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <utility>

#if defined(_WIN32)
	#include <Windows.h>
	#define RV_GLAPI __stdcall
#else
	#define RV_GLAPI
#endif

#include "ReverieGUI/Core.h"

namespace Reverie
{
	namespace
	{
		// GL 헤더와 로더는 앱마다 다르고 함께 쓰면 부딪힌다. 쓰는 것만 여기서 직접 정의한다.
		using GLenum = unsigned int;
		using GLuint = unsigned int;
		using GLint = int;
		using GLsizei = int;
		using GLboolean = unsigned char;
		using GLfloat = float;
		using GLchar = char;
		using GLsizeiptr = std::ptrdiff_t;
		using GLintptr = std::ptrdiff_t;

		constexpr GLboolean GL_FALSE = 0;
		constexpr GLboolean GL_TRUE = 1;
		constexpr GLenum GL_TRIANGLES = 0x0004;
		constexpr GLenum GL_ONE = 1;
		constexpr GLenum GL_SRC_ALPHA = 0x0302;
		constexpr GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
		constexpr GLenum GL_FRONT_AND_BACK = 0x0408;
		constexpr GLenum GL_CULL_FACE = 0x0B44;
		constexpr GLenum GL_DEPTH_TEST = 0x0B71;
		constexpr GLenum GL_STENCIL_TEST = 0x0B90;
		constexpr GLenum GL_BLEND = 0x0BE2;
		constexpr GLenum GL_COLOR_LOGIC_OP = 0x0BF2;
		constexpr GLenum GL_SCISSOR_TEST = 0x0C11;
		constexpr GLenum GL_EXTENSIONS = 0x1F03;
		constexpr GLenum GL_UNPACK_ROW_LENGTH = 0x0CF2;
		constexpr GLenum GL_UNPACK_SKIP_ROWS = 0x0CF3;
		constexpr GLenum GL_UNPACK_SKIP_PIXELS = 0x0CF4;
		constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
		constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
		constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
		constexpr GLenum GL_UNSIGNED_INT = 0x1405;
		constexpr GLenum GL_FLOAT = 0x1406;
		constexpr GLenum GL_RGBA = 0x1908;
		constexpr GLenum GL_FILL = 0x1B02;
		constexpr GLenum GL_LINEAR = 0x2601;
		constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
		constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
		constexpr GLenum GL_TEXTURE_WRAP_S = 0x2802;
		constexpr GLenum GL_TEXTURE_WRAP_T = 0x2803;
		constexpr GLenum GL_FUNC_ADD = 0x8006;
		constexpr GLenum GL_RGBA8 = 0x8058;
		constexpr GLenum GL_CLAMP_TO_EDGE = 0x812F;
		constexpr GLenum GL_MAJOR_VERSION = 0x821B;
		constexpr GLenum GL_MINOR_VERSION = 0x821C;
		constexpr GLenum GL_NUM_EXTENSIONS = 0x821D;
		constexpr GLenum GL_TEXTURE0 = 0x84C0;
		constexpr GLenum GL_ARRAY_BUFFER = 0x8892;
		constexpr GLenum GL_ELEMENT_ARRAY_BUFFER = 0x8893;
		constexpr GLenum GL_STREAM_DRAW = 0x88E0;
		constexpr GLenum GL_PIXEL_UNPACK_BUFFER = 0x88EC;
		constexpr GLenum GL_FRAGMENT_SHADER = 0x8B30;
		constexpr GLenum GL_VERTEX_SHADER = 0x8B31;
		constexpr GLenum GL_COMPILE_STATUS = 0x8B81;
		constexpr GLenum GL_LINK_STATUS = 0x8B82;
		constexpr GLenum GL_RASTERIZER_DISCARD = 0x8C89;
		constexpr GLenum GL_UPPER_LEFT = 0x8CA2;
		constexpr GLenum GL_FRAMEBUFFER_SRGB = 0x8DB9;
		constexpr GLenum GL_CLIP_ORIGIN = 0x935C;

		// 이름, 반환 타입, 매개변수
#define RV_GL_FUNCTIONS(X) \
		X(ActiveTexture, void, (GLenum)) \
		X(AttachShader, void, (GLuint, GLuint)) \
		X(BindBuffer, void, (GLenum, GLuint)) \
		X(BindSampler, void, (GLuint, GLuint)) \
		X(BindTexture, void, (GLenum, GLuint)) \
		X(BindVertexArray, void, (GLuint)) \
		X(BlendEquation, void, (GLenum)) \
		X(BlendFuncSeparate, void, (GLenum, GLenum, GLenum, GLenum)) \
		X(BufferData, void, (GLenum, GLsizeiptr, const void*, GLenum)) \
		X(BufferSubData, void, (GLenum, GLintptr, GLsizeiptr, const void*)) \
		X(ColorMask, void, (GLboolean, GLboolean, GLboolean, GLboolean)) \
		X(CompileShader, void, (GLuint)) \
		X(CreateProgram, GLuint, ()) \
		X(CreateShader, GLuint, (GLenum)) \
		X(DeleteBuffers, void, (GLsizei, const GLuint*)) \
		X(DeleteProgram, void, (GLuint)) \
		X(DeleteSamplers, void, (GLsizei, const GLuint*)) \
		X(DeleteShader, void, (GLuint)) \
		X(DeleteTextures, void, (GLsizei, const GLuint*)) \
		X(DeleteVertexArrays, void, (GLsizei, const GLuint*)) \
		X(Disable, void, (GLenum)) \
		X(DrawElementsBaseVertex, void, (GLenum, GLsizei, GLenum, const void*, GLint)) \
		X(Enable, void, (GLenum)) \
		X(EnableVertexAttribArray, void, (GLuint)) \
		X(GenBuffers, void, (GLsizei, GLuint*)) \
		X(GenSamplers, void, (GLsizei, GLuint*)) \
		X(GenTextures, void, (GLsizei, GLuint*)) \
		X(GenVertexArrays, void, (GLsizei, GLuint*)) \
		X(GetIntegerv, void, (GLenum, GLint*)) \
		X(GetProgramInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*)) \
		X(GetProgramiv, void, (GLuint, GLenum, GLint*)) \
		X(GetShaderInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*)) \
		X(GetShaderiv, void, (GLuint, GLenum, GLint*)) \
		X(GetStringi, const unsigned char*, (GLenum, GLuint)) \
		X(GetUniformLocation, GLint, (GLuint, const GLchar*)) \
		X(LinkProgram, void, (GLuint)) \
		X(PixelStorei, void, (GLenum, GLint)) \
		X(PolygonMode, void, (GLenum, GLenum)) \
		X(SamplerParameteri, void, (GLuint, GLenum, GLint)) \
		X(Scissor, void, (GLint, GLint, GLsizei, GLsizei)) \
		X(ShaderSource, void, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
		X(TexImage2D, void, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
		X(TexSubImage2D, void, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
		X(Uniform4f, void, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
		X(UseProgram, void, (GLuint)) \
		X(VertexAttribPointer, void, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
		X(Viewport, void, (GLint, GLint, GLsizei, GLsizei))

		struct Functions
		{
#define RV_GL_DECLARE(_name, _result, _parameters) _result (RV_GLAPI* _name) _parameters = nullptr;
			RV_GL_FUNCTIONS(RV_GL_DECLARE)
#undef RV_GL_DECLARE

			// 하나라도 없으면 false
			bool Load(OpenGLLoader _loader)
			{
				bool complete = true;
#define RV_GL_LOAD(_name, _result, _parameters) \
				_name = reinterpret_cast<_result (RV_GLAPI*) _parameters>(_loader("gl" #_name)); \
				complete = complete && _name != nullptr;
				RV_GL_FUNCTIONS(RV_GL_LOAD)
#undef RV_GL_LOAD
				return complete;
			}
		};

#if defined(_WIN32)
		void* LoadDefault(const char* _name)
		{
			static const HMODULE module = LoadLibraryW(L"opengl32.dll");
			if (module == nullptr)
				return nullptr;

			// 1.1보다 새로운 함수는 wglGetProcAddress가, 나머지는 DLL이 알고 있다.
			// 드라이버에 따라 없는 함수에 0 대신 1, 2, 3, -1을 돌려주기도 한다.
			using GetProc = PROC(WINAPI*)(LPCSTR);
			static const auto getProc = reinterpret_cast<GetProc>(reinterpret_cast<void*>(GetProcAddress(module, "wglGetProcAddress")));
			void* function = getProc != nullptr ? reinterpret_cast<void*>(getProc(_name)) : nullptr;
			const auto address = reinterpret_cast<std::intptr_t>(function);
			if (address >= -1 && address <= 3)
				function = reinterpret_cast<void*>(GetProcAddress(module, _name));
			return function;
		}
#endif

		constexpr char VertexSource[] = R"(#version 330 core
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
uniform vec4 transform;   // xy: 배율, zw: 이동
out vec2 pixelUv;
out vec4 pixelColor;
void main()
{
    pixelUv = uv;
    pixelColor = color;
    gl_Position = vec4(position * transform.xy + transform.zw, 0.0, 1.0);
}
)";

		constexpr char FragmentSource[] = R"(#version 330 core
in vec2 pixelUv;
in vec4 pixelColor;
uniform sampler2D uiTexture;
layout(location = 0) out vec4 outColor;
void main()
{
    outColor = texture(uiTexture, pixelUv) * pixelColor;
}
)";

		bool HasExtension(const Functions& _gl, const char* _name)
		{
			GLint count = 0;
			_gl.GetIntegerv(GL_NUM_EXTENSIONS, &count);
			for (GLint i = 0; i < count; ++i)
			{
				const auto* extension = reinterpret_cast<const char*>(_gl.GetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
				if (extension != nullptr && std::strcmp(extension, _name) == 0)
					return true;
			}
			return false;
		}

		void PrintError(const char* _text)
		{
#if defined(_WIN32)
			OutputDebugStringA(_text);
#else
			std::fprintf(stderr, "ReverieOpenGL: %s\n", _text);
#endif
		}
	}

	struct OpenGLRenderer::Impl
	{
		Functions gl;
		GLuint    program = 0;
		GLint     transformLocation = -1;
		GLuint    sampler = 0;
		GLuint    vertexBuffer = 0;
		GLuint    indexBuffer = 0;
		bool      hasClipControl = false;    // 4.5나 확장이 없으면 물어보는 것이 오류다

		std::unordered_map<TextureId, GLuint> libraryTextures;

		~Impl();
		bool   CreatePipeline();
		GLuint CompileShader(GLenum _type, const char* _source);
		void   CreateTexture(const TextureRequest& _request);
		void   UpdateTexture(const TextureRequest& _request);
		void   PrepareUpload(const TextureRequest& _request);
		void   FinishUpload();
		void   UploadGeometry(const DrawData& _drawData);
		void   BindPipeline(Vec2 _displaySize);
		GLuint FindTexture(TextureId _id) const;
	};

	// ---------------------------------------------------------------- 생성

	OpenGLRenderer::OpenGLRenderer() = default;
	OpenGLRenderer::~OpenGLRenderer() = default;

	bool OpenGLRenderer::Initialize(OpenGLLoader _loader)
	{
#if defined(_WIN32)
		if (_loader == nullptr)
			_loader = LoadDefault;
#endif
		RV_ASSERT(_loader != nullptr);
		if (_loader == nullptr)
			return false;

		Functions functions;
		if (!functions.Load(_loader))
			return false;

		GLint major = 0, minor = 0;
		functions.GetIntegerv(GL_MAJOR_VERSION, &major);
		functions.GetIntegerv(GL_MINOR_VERSION, &minor);
		const int version = major * 10 + minor;
		if (version < 33)    // 컨텍스트가 붙어 있지 않으면 0이다
			return false;

		auto created = std::make_unique<Impl>();
		created->gl = functions;
		created->hasClipControl = version >= 45 || HasExtension(functions, "GL_ARB_clip_control");
		if (!created->CreatePipeline())
			return false;

		impl = std::move(created);
		return true;
	}

	OpenGLRenderer::Impl::~Impl()
	{
		if (gl.DeleteProgram == nullptr)
			return;
		for (const auto& [id, texture] : libraryTextures)
			gl.DeleteTextures(1, &texture);
		gl.DeleteBuffers(1, &vertexBuffer);    // 0은 무시한다
		gl.DeleteBuffers(1, &indexBuffer);
		gl.DeleteSamplers(1, &sampler);
		gl.DeleteProgram(program);
	}

	GLuint OpenGLRenderer::Impl::CompileShader(GLenum _type, const char* _source)
	{
		const GLuint shader = gl.CreateShader(_type);
		gl.ShaderSource(shader, 1, &_source, nullptr);
		gl.CompileShader(shader);

		GLint compiled = 0;
		gl.GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
		if (compiled == 0)
		{
			char log[1024] = {};
			gl.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
			PrintError(log);
			gl.DeleteShader(shader);
			return 0;
		}
		return shader;
	}

	bool OpenGLRenderer::Impl::CreatePipeline()
	{
		const GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, VertexSource);
		const GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, FragmentSource);
		GLint linked = 0;
		if (vertexShader != 0 && fragmentShader != 0)
		{
			program = gl.CreateProgram();
			gl.AttachShader(program, vertexShader);
			gl.AttachShader(program, fragmentShader);
			gl.LinkProgram(program);
			gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
			if (linked == 0)
			{
				char log[1024] = {};
				gl.GetProgramInfoLog(program, sizeof(log), nullptr, log);
				PrintError(log);
			}
		}
		gl.DeleteShader(vertexShader);    // 프로그램이 붙잡고 있는 동안은 남아 있다
		gl.DeleteShader(fragmentShader);
		if (linked == 0)
			return false;
		transformLocation = gl.GetUniformLocation(program, "transform");

		// 앱 텍스처의 설정과 상관없이 같은 방식으로 읽는다
		gl.GenSamplers(1, &sampler);
		gl.SamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		gl.SamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		gl.SamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		gl.SamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		gl.GenBuffers(1, &vertexBuffer);
		gl.GenBuffers(1, &indexBuffer);
		return true;
	}

	// ---------------------------------------------------------------- 텍스처

	// 앱이 바꿔 둔 업로드 설정이 남아 있으면 엉뚱한 곳을 읽는다
	void OpenGLRenderer::Impl::PrepareUpload(const TextureRequest& _request)
	{
		gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
		gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
		gl.PixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(_request.rowPitch / 4));
		gl.PixelStorei(GL_UNPACK_SKIP_ROWS, 0);
		gl.PixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
		gl.ActiveTexture(GL_TEXTURE0);
	}

	void OpenGLRenderer::Impl::FinishUpload()
	{
		gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);    // GL의 기본값
		gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		gl.BindTexture(GL_TEXTURE_2D, 0);
	}

	void OpenGLRenderer::Impl::CreateTexture(const TextureRequest& _request)
	{
		GLuint& texture = libraryTextures[_request.id];
		if (texture == 0)
			gl.GenTextures(1, &texture);

		PrepareUpload(_request);
		gl.BindTexture(GL_TEXTURE_2D, texture);
		gl.TexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(GL_RGBA8), static_cast<GLsizei>(_request.width), static_cast<GLsizei>(_request.height),
			0, GL_RGBA, GL_UNSIGNED_BYTE, _request.pixels);
		FinishUpload();
	}

	void OpenGLRenderer::Impl::UpdateTexture(const TextureRequest& _request)
	{
		const GLuint texture = FindTexture(_request.id);
		if (texture == 0)
			return;

		PrepareUpload(_request);
		gl.BindTexture(GL_TEXTURE_2D, texture);
		gl.TexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(_request.x), static_cast<GLint>(_request.y),
			static_cast<GLsizei>(_request.width), static_cast<GLsizei>(_request.height), GL_RGBA, GL_UNSIGNED_BYTE, _request.pixels);
		FinishUpload();
	}

	GLuint OpenGLRenderer::Impl::FindTexture(TextureId _id) const
	{
		if (!IsLibraryTexture(_id))
			return static_cast<GLuint>(_id);

		const auto found = libraryTextures.find(_id);
		RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
		return found != libraryTextures.end() ? found->second : 0;
	}

	// ---------------------------------------------------------------- 그리기

	// 모든 DrawList를 버퍼 하나에 차례로 이어 붙인다. BufferData로 새 메모리를 받으므로
	// GPU가 지난 프레임의 것을 아직 읽고 있어도 기다리지 않는다.
	void OpenGLRenderer::Impl::UploadGeometry(const DrawData& _drawData)
	{
		gl.BindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
		gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer);
		gl.BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(_drawData.totalVertices * sizeof(Vertex)), nullptr, GL_STREAM_DRAW);
		gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(_drawData.totalIndices * sizeof(Index)), nullptr, GL_STREAM_DRAW);

		GLintptr vertexOffset = 0;
		GLintptr indexOffset = 0;
		for (const DrawList* list : _drawData.lists)
		{
			const auto vertices = std::as_bytes(list->GetVertices());
			const auto indices = std::as_bytes(list->GetIndices());
			gl.BufferSubData(GL_ARRAY_BUFFER, vertexOffset, static_cast<GLsizeiptr>(vertices.size()), vertices.data());
			gl.BufferSubData(GL_ELEMENT_ARRAY_BUFFER, indexOffset, static_cast<GLsizeiptr>(indices.size()), indices.data());
			vertexOffset += static_cast<GLintptr>(vertices.size());
			indexOffset += static_cast<GLintptr>(indices.size());
		}
	}

	void OpenGLRenderer::Impl::BindPipeline(Vec2 _displaySize)
	{
		const auto attribute = [&](GLuint _index, GLint _count, GLenum _type, GLboolean _normalized, std::size_t _offset)
		{
			gl.EnableVertexAttribArray(_index);
			gl.VertexAttribPointer(_index, _count, _type, _normalized, sizeof(Vertex), reinterpret_cast<const void*>(_offset));
		};
		attribute(0, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, position));
		attribute(1, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv));
		attribute(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));

		// 그리는 순서가 겹침 순서다. 앱이 켜 둔 것 가운데 결과를 바꾸는 것을 끈다.
		for (GLenum capability : { GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_COLOR_LOGIC_OP, GL_RASTERIZER_DISCARD, GL_FRAMEBUFFER_SRGB })
			gl.Disable(capability);
		gl.Enable(GL_SCISSOR_TEST);
		gl.Enable(GL_BLEND);
		gl.BlendEquation(GL_FUNC_ADD);
		gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		gl.Viewport(0, 0, static_cast<GLsizei>(std::lround(_displaySize.x)), static_cast<GLsizei>(std::lround(_displaySize.y)));

		// 화면의 위쪽은 보통 클립 좌표의 +1이고, 앱이 glClipControl로 뒤집었으면 -1이다
		GLint clipOrigin = 0;
		if (hasClipControl)
			gl.GetIntegerv(GL_CLIP_ORIGIN, &clipOrigin);
		const float top = clipOrigin == static_cast<GLint>(GL_UPPER_LEFT) ? -1.0f : 1.0f;

		gl.UseProgram(program);
		gl.Uniform4f(transformLocation, 2.0f / _displaySize.x, -2.0f * top / _displaySize.y, -1.0f, top);
		gl.ActiveTexture(GL_TEXTURE0);
		gl.BindSampler(0, sampler);
	}

	void OpenGLRenderer::Render(const DrawData& _drawData)
	{
		RV_ASSERT(impl && "Initialize를 먼저 불러야 한다");
		if (!impl)
			return;

		for (const TextureRequest& request : _drawData.textureRequests)
		{
			if (request.kind == TextureRequestKind::Create)
				impl->CreateTexture(request);
			else
				impl->UpdateTexture(request);
		}

		if (_drawData.lists.empty() || _drawData.displaySize.x <= 0.0f || _drawData.displaySize.y <= 0.0f)
			return;

		// VAO는 컨텍스트끼리 공유되지 않는다. 다른 컨텍스트에서 그려도 되도록 그때그때 만든다.
		const Functions& gl = impl->gl;
		GLuint vertexArray = 0;
		gl.GenVertexArrays(1, &vertexArray);
		gl.BindVertexArray(vertexArray);
		impl->UploadGeometry(_drawData);
		impl->BindPipeline(_drawData.displaySize);

		const long height = std::lround(_drawData.displaySize.y);
		std::size_t indexOffset = 0;
		std::size_t vertexOffset = 0;
		for (const DrawList* list : _drawData.lists)
		{
			for (const DrawCommand& command : list->GetCommands())
			{
				const GLuint texture = impl->FindTexture(command.texture);
				if (texture == 0)
					continue;

				// GL의 가위 영역은 왼쪽 아래가 원점이다
				const long left = std::lround(command.clipRect.x);
				const long top = std::lround(command.clipRect.y);
				const long right = std::lround(command.clipRect.Right());
				const long bottom = std::lround(command.clipRect.Bottom());
				gl.Scissor(left, height - bottom, right - left, bottom - top);
				gl.BindTexture(GL_TEXTURE_2D, texture);
				gl.DrawElementsBaseVertex(GL_TRIANGLES, static_cast<GLsizei>(command.indexCount), GL_UNSIGNED_INT,
					reinterpret_cast<const void*>((indexOffset + command.firstIndex) * sizeof(Index)), static_cast<GLint>(vertexOffset));
			}
			indexOffset += list->GetIndices().size();
			vertexOffset += list->GetVertices().size();
		}

		// 남겨 두면 앱의 다음 그리기에 몰래 끼어드는 것만 푼다
		gl.BindVertexArray(0);
		gl.DeleteVertexArrays(1, &vertexArray);
		gl.BindSampler(0, 0);
		gl.BindTexture(GL_TEXTURE_2D, 0);
		gl.UseProgram(0);
		gl.Disable(GL_SCISSOR_TEST);    // 켜져 있으면 다음 glClear가 마지막 영역만 지운다
	}
}
