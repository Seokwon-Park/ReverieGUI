#include <cstdio>

#include <ReverieGUI/ReverieGUI.h>

// 아직 창이 없다. 창과 백엔드가 생기기 전까지는 프레임 흐름만 보여 준다.
int main()
{
	Reverie::Context context;

	for (int i = 0; i < 3; ++i)
	{
		context.BeginFrame(1.0f / 60.0f, { 1280.0f, 720.0f });
		context.EndFrame();
	}

	std::printf("ReverieGUI: %llu frames\n", static_cast<unsigned long long>(context.GetFrameCount()));
	return 0;
}
