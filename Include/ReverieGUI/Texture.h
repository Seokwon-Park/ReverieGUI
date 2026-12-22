#pragma once
#include <cstdint>

namespace Reverie
{
	// 텍스처를 가리키는 번호. Core는 값의 뜻을 모르고 백엔드에 그대로 넘긴다.
	//   최상위 비트 1: ReverieGUI가 TextureRequest로 만들어 달라고 한 텍스처
	//   최상위 비트 0: 앱이 준 텍스처. 뜻은 백엔드가 정한다 (DX11은 ID3D11ShaderResourceView*)
	using TextureId = std::uint64_t;

	inline constexpr TextureId InvalidTexture = 0;
	inline constexpr TextureId LibraryTextureBit = TextureId(1) << 63;

	[[nodiscard]] constexpr bool IsLibraryTexture(TextureId _id) { return (_id & LibraryTextureBit) != 0; }

	// Core -> 백엔드: 이 픽셀로 텍스처를 만들어 id로 찾을 수 있게 해 달라.
	// pixels는 다음 BeginFrame 전까지만 유효하다.
	struct TextureRequest
	{
		TextureId           id = InvalidTexture;
		std::uint32_t       width = 0;
		std::uint32_t       height = 0;
		std::uint32_t       rowPitch = 0;       // 한 줄의 바이트 수
		const std::uint8_t* pixels = nullptr;   // R8G8B8A8
	};
}
