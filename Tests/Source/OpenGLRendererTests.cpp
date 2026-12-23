// OpenGL에는 Windows에 들어 있는 소프트웨어 디바이스가 없어서 이 PC의 드라이버로 돌린다. 창은 보이지 않는다.
#include <cstdint>
#include <cstring>
#include <vector>

#include <Windows.h>

#include "DX11Target.h"
#include "ReverieOpenGL.h"

#include <GL/gl.h>

#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

using namespace Reverie;
using namespace Reverie::Test;

namespace
{
	constexpr GLenum FramebufferTarget = 0x8D40;      // GL_FRAMEBUFFER
	constexpr GLenum ColorAttachment = 0x8CE0;        // GL_COLOR_ATTACHMENT0
	constexpr GLenum DebugSeverityNotification = 0x826B;
	constexpr GLenum DebugTypePerformance = 0x8250;    // glReadPixels로 그림을 읽어 올 때 나온다

	template<typename Func>
	Func LoadGL(const char* _name) { return reinterpret_cast<Func>(reinterpret_cast<void*>(wglGetProcAddress(_name))); }

	struct HiddenWindow
	{
		HWND  window = nullptr;
		HDC   dc = nullptr;
		HGLRC rc = nullptr;

		HiddenWindow() = default;
		HiddenWindow(const HiddenWindow&) = delete;
		HiddenWindow& operator=(const HiddenWindow&) = delete;
		~HiddenWindow()
		{
			if (rc != nullptr)
			{
				wglMakeCurrent(nullptr, nullptr);
				wglDeleteContext(rc);
			}
			if (window != nullptr)
			{
				ReleaseDC(window, dc);
				DestroyWindow(window);
			}
		}
	};

	// 창이 부모라서 renderer보다 나중에 사라진다. 렌더러를 지울 때 컨텍스트가 붙어 있어야 한다.
	struct OpenGLTarget : HiddenWindow, TargetBase
	{
		using GenObjects = void(APIENTRY*)(GLsizei, GLuint*);
		using BindObject = void(APIENTRY*)(GLenum, GLuint);
		using DebugCallback = void(APIENTRY*)(GLenum, GLenum, GLuint, GLenum, GLsizei, const char*, const void*);

		GLuint              texture = 0;
		std::vector<GLuint> appTextures;
		int                 errors = 0;
		OpenGLRenderer      renderer;

		static bool IsAvailable()
		{
			static const bool available = []
			{
				OpenGLTarget target;
				return target.CreateContext();
			}();
			return available;
		}

		static void APIENTRY OnMessage(GLenum, GLenum _type, GLuint, GLenum _severity, GLsizei, const char* _message, const void* _user)
		{
			if (_severity == DebugSeverityNotification || _type == DebugTypePerformance)
				return;
			std::printf("    %s\n", _message);
			++*static_cast<int*>(const_cast<void*>(_user));
		}

		bool CreateContext()
		{
			window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
			if (window == nullptr)
				return false;
			dc = GetDC(window);
			PIXELFORMATDESCRIPTOR format = { sizeof(format), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 };
			if (!SetPixelFormat(dc, ChoosePixelFormat(dc, &format), &format))
				return false;

			// 새 컨텍스트를 만드는 함수도 컨텍스트가 있어야 찾을 수 있다
			const HGLRC temporary = wglCreateContext(dc);
			if (temporary == nullptr || !wglMakeCurrent(dc, temporary))
				return false;
			using CreateContextAttribs = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
			const auto create = LoadGL<CreateContextAttribs>("wglCreateContextAttribsARB");
			const int attributes[] = { 0x2091, 3, 0x2092, 3, 0x9126, 1, 0x2094, 1, 0 };    // 3.3 이상, core, debug
			rc = create != nullptr ? create(dc, nullptr, attributes) : nullptr;
			wglMakeCurrent(nullptr, nullptr);
			wglDeleteContext(temporary);
			return rc != nullptr && wglMakeCurrent(dc, rc);
		}

		bool Create(int _size)
		{
			Resize(_size);
			if (!CreateContext())
				return false;
			if (const auto debug = LoadGL<void(APIENTRY*)(DebugCallback, const void*)>("glDebugMessageCallback"))
			{
				glEnable(0x92E0);    // GL_DEBUG_OUTPUT
				glEnable(0x8242);    // GL_DEBUG_OUTPUT_SYNCHRONOUS
				debug(&OnMessage, &errors);
			}

			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, _size, _size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			GLuint framebuffer = 0;    // 컨텍스트와 함께 사라진다
			LoadGL<GenObjects>("glGenFramebuffers")(1, &framebuffer);
			LoadGL<BindObject>("glBindFramebuffer")(FramebufferTarget, framebuffer);
			LoadGL<void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint)>("glFramebufferTexture2D")(FramebufferTarget, ColorAttachment, GL_TEXTURE_2D, texture, 0);
			return renderer.Initialize();
		}

		bool Render(const DrawData& _data)
		{
			glClearColor(0, 0, 0, 1);
			glClear(GL_COLOR_BUFFER_BIT);
			renderer.Render(_data);
			return Read();
		}

		bool Read()
		{
			std::vector<Color> flipped(pixels.size());    // 첫 줄이 맨 아래다
			glPixelStorei(GL_PACK_ALIGNMENT, 1);
			glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
			for (int y = 0; y < size; ++y)
				std::memcpy(&pixels[static_cast<std::size_t>(y) * size], &flipped[static_cast<std::size_t>(size - 1 - y) * size], size * sizeof(Color));
			return glGetError() == GL_NO_ERROR;
		}

		TextureId AddTexture(int _width, int _height, const Color* _texels)
		{
			GLuint created = 0;
			glGenTextures(1, &created);
			glBindTexture(GL_TEXTURE_2D, created);    // 밉맵 설정을 일부러 기본값으로 둔다. 렌더러의 샘플러가 덮어야 한다
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, _width, _height, 0, GL_RGBA, GL_UNSIGNED_BYTE, _texels);
			return OpenGLRenderer::ToTextureId(created);
		}

		int GetErrorCount() const { return errors; }
	};

	// 앱이 다른 것을 그리느라 바꿔 둔 상태
	void DisturbState()
	{
		glEnable(GL_CULL_FACE);
		glCullFace(GL_FRONT_AND_BACK);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(GL_NEVER);
		glEnable(GL_STENCIL_TEST);
		glStencilFunc(GL_NEVER, 1, 0xFF);
		glEnable(GL_COLOR_LOGIC_OP);
		glLogicOp(GL_INVERT);
		glEnable(0x8C89);    // GL_RASTERIZER_DISCARD
		glEnable(0x8DB9);    // GL_FRAMEBUFFER_SRGB
		glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		glColorMask(GL_FALSE, GL_FALSE, GL_TRUE, GL_TRUE);
		glViewport(5, 5, 10, 10);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 7);
		glPixelStorei(GL_UNPACK_SKIP_ROWS, 3);
		glPixelStorei(GL_UNPACK_SKIP_PIXELS, 2);
		LoadGL<void(APIENTRY*)(GLenum)>("glBlendEquation")(0x800B);    // GL_FUNC_REVERSE_SUBTRACT
		LoadGL<void(APIENTRY*)(GLenum)>("glActiveTexture")(0x84C3);    // GL_TEXTURE3
		GLuint buffer = 0;
		LoadGL<OpenGLTarget::GenObjects>("glGenBuffers")(1, &buffer);
		LoadGL<OpenGLTarget::BindObject>("glBindBuffer")(0x88EC, buffer);    // GL_PIXEL_UNPACK_BUFFER
	}
}

RENDERER_TESTS(OpenGL, OpenGLTarget)

TEST(OpenGL, MatchesDX11)
{
	if (!OpenGLTarget::IsAvailable())
		SKIP("no OpenGL driver");
	MatchesDX11<OpenGLTarget>();
}

TEST(OpenGL, IgnoresStateLeftByApp)
{
	if (!OpenGLTarget::IsAvailable())
		SKIP("no OpenGL driver");
	OpenGLTarget target;
	Context context;
	REQUIRE(target.Create(64));
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	for (int frame = 0; frame < 2; ++frame)    // 첫 프레임은 글꼴 텍스처를 올리고, 둘째는 그리기만 한다
	{
		context.BeginFrame(0.0f, { 64, 64 });
		context.GetDrawList().AddText(*font, { 10, 20 }, Orange, "A");
		context.EndFrame();

		glClearColor(0, 0, 0, 1);
		glClear(GL_COLOR_BUFFER_BIT);
		DisturbState();
		target.renderer.Render(context.GetDrawData());
		REQUIRE(target.Read());
		CHECK(CountWrong(target, Orange, [](int _x, int _y) { return _x >= 11 && _x < 19 && _y >= 22 && _y < 32; }) == 0);
	}

	// 다음 그리기에 끼어들 것을 남기지 않는다
	GLint program = -1, vertexArray = -1;
	glGetIntegerv(0x8B8D, &program);        // GL_CURRENT_PROGRAM
	glGetIntegerv(0x85B5, &vertexArray);    // GL_VERTEX_ARRAY_BINDING
	CHECK(program == 0 && vertexArray == 0 && !glIsEnabled(GL_SCISSOR_TEST));
	CHECK(target.GetErrorCount() == 0);
}

// DaydreamEngine은 다른 API와 맞추려고 클립 좌표를 뒤집어 쓴다
TEST(OpenGL, UpperLeftClipOriginDrawsTheSame)
{
	if (!OpenGLTarget::IsAvailable())
		SKIP("no OpenGL driver");
	OpenGLTarget target;
	Context context;
	REQUIRE(target.Create(64));
	const auto clipControl = LoadGL<void(APIENTRY*)(GLenum, GLenum)>("glClipControl");
	if (clipControl == nullptr)
		SKIP("glClipControl needs OpenGL 4.5");
	clipControl(0x8CA2, 0x935F);    // GL_UPPER_LEFT, GL_ZERO_TO_ONE
	REQUIRE(DrawFrame(target, context, [](DrawList& _list)
	{
		_list.PushClipRect({ 0, 0, 64, 24 });
		_list.AddRectFilled({ 10, 20, 30, 8 }, Orange);
		_list.PopClipRect();
	}));
	CHECK(CountWrong(target, Orange, [](int _x, int _y) { return _x >= 10 && _x < 40 && _y >= 20 && _y < 24; }) == 0);
	CHECK(target.GetErrorCount() == 0);
}

// 엔진은 메인 스레드의 컨텍스트에서 만들고 렌더 스레드의 컨텍스트에서 그린다
TEST(OpenGL, DrawsFromSharedContext)
{
	if (!OpenGLTarget::IsAvailable())
		SKIP("no OpenGL driver");
	OpenGLTarget target;
	Context context;
	REQUIRE(target.Create(64));
	REQUIRE(DrawFrame(target, context, [](DrawList& _list) { _list.AddRectFilled({ 0, 0, 8, 8 }, Red); }));
	glFinish();

	using CreateContextAttribs = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
	const int attributes[] = { 0x2091, 3, 0x2092, 3, 0x9126, 1, 0 };
	const HGLRC shared = LoadGL<CreateContextAttribs>("wglCreateContextAttribsARB")(target.dc, target.rc, attributes);
	REQUIRE(shared != nullptr);
	wglMakeCurrent(target.dc, shared);
	GLuint framebuffer = 0;
	LoadGL<OpenGLTarget::GenObjects>("glGenFramebuffers")(1, &framebuffer);
	LoadGL<OpenGLTarget::BindObject>("glBindFramebuffer")(FramebufferTarget, framebuffer);
	LoadGL<void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint)>("glFramebufferTexture2D")(FramebufferTarget, ColorAttachment, GL_TEXTURE_2D, target.texture, 0);
	CHECK(DrawFrame(target, context, [](DrawList& _list) { _list.AddRectFilled({ 0, 0, 16, 16 }, Green); }));
	CHECK(CountWrong(target, Green, [](int _x, int _y) { return _x < 16 && _y < 16; }) == 0);
	wglMakeCurrent(target.dc, target.rc);
	wglDeleteContext(shared);
}

TEST(OpenGL, InitializeFailsWithoutContext)
{
	OpenGLRenderer renderer;
	CHECK(!renderer.Initialize());
}
