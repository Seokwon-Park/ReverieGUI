#pragma once
#include <memory>

#include "ReverieGUI/DrawList.h"

namespace Reverie
{
	// 이름으로 OpenGL 함수의 주소를 찾는 함수. 없으면 nullptr를 돌려준다.
	using OpenGLLoader = void* (*)(const char* _name);

	// DrawData를 OpenGL 3.3 이상(core)으로 그린다. 창과 GL 컨텍스트는 만들지 않고 앱의 것을 쓴다.
	// 텍스처 번호가 겹치지 않도록 Context 하나에 렌더러 하나를 쓴다.
	//
	// 만들고, 그리고, 지울 때 모두 GL 컨텍스트가 그 스레드에 붙어 있어야 한다.
	// 자원을 공유하는 컨텍스트라면 만든 것과 그리는 것이 달라도 된다.
	class OpenGLRenderer
	{
	public:
		OpenGLRenderer();
		~OpenGLRenderer();

		OpenGLRenderer(const OpenGLRenderer&) = delete;
		OpenGLRenderer& operator=(const OpenGLRenderer&) = delete;

		// 셰이더와 버퍼를 만든다. 실패하면 false.
		// Windows에서는 _loader를 주지 않아도 된다. 다른 곳에서는 창 라이브러리의 것을 준다:
		//   renderer.Initialize([](const char* name) { return reinterpret_cast<void*>(glfwGetProcAddress(name)); });
		[[nodiscard]] bool Initialize(OpenGLLoader _loader = nullptr);

		// 지금 묶여 있는 프레임버퍼에 그린다. EndFrame마다 한 번 부르고, 앱의 창 밖으로 나간 창이 있으면 이어서 그것마다 한 번씩 부른다.
		// 화면 크기가 0이면 그리지 않고 텍스처 요청만 처리하므로, 최소화된 동안에도 불러야 한다.
		// 블렌드, 뷰포트 같은 상태를 바꾸고 되돌리지 않는다. 프로그램, VAO, 샘플러는 풀어 둔다.
		// 앱이 glClipControl로 위아래를 뒤집었어도 화면에는 똑바로 나온다.
		void Render(const DrawData& _drawData);

		// 앱의 GL_TEXTURE_2D를 AddImage에 넘길 번호로 바꾼다. Render가 끝날 때까지 앱이 살려 두어야 한다.
		// 프레임버퍼로 쓰던 텍스처는 첫 줄이 맨 아래라서 뒤집혀 보인다. AddImage의 _uv를 { 0, 1, 1, -1 }로 준다.
		[[nodiscard]] static TextureId ToTextureId(unsigned int _texture) { return _texture; }

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
