-- 백엔드마다 StaticLib 하나. 쓰는 쪽은 필요한 것만 링크한다.
-- ReverieGUI의 premake5.lua를 먼저 include해야 한다 (RV_DAYDREAMMATH_DIR).

-- Liminal 위치. 정하지 않으면 이 레포 옆의 Liminal 폴더를 쓰고, 없으면 Liminal 백엔드를 만들지 않는다.
-- Liminal 프로젝트를 include하는 것은 워크스페이스의 일이다 (단독 빌드는 Standalone.lua).
RV_LIMINAL_DIR = path.getabsolute(RV_LIMINAL_DIR or path.join(_SCRIPT_DIR, "../../Liminal"))
if not os.isfile(path.join(RV_LIMINAL_DIR, "Include/Liminal/Liminal.h")) then
    RV_LIMINAL_DIR = nil
end

-- Vulkan SDK 위치. 정하지 않으면 VULKAN_SDK 환경 변수를 쓰고, 없으면 Vulkan 백엔드를 만들지 않는다. 헤더만 쓴다.
RV_VULKAN_INCLUDE_DIR = nil
local vulkanSdk = RV_VULKAN_SDK_DIR or os.getenv("VULKAN_SDK")
if vulkanSdk then
    for _, name in ipairs { "Include", "include" } do
        if not RV_VULKAN_INCLUDE_DIR and os.isfile(path.join(vulkanSdk, name, "vulkan/vulkan_core.h")) then
            RV_VULKAN_INCLUDE_DIR = path.join(vulkanSdk, name)
        end
    end
end

local function BackendProject(_name, _dir, _externalInclude)
    project(_name)
        kind "StaticLib"
        language "C++"
        cppdialect "C++20"
        staticruntime "off"
        characterset "Unicode"

        targetdir "../Build/Bin/%{cfg.buildcfg}/%{prj.name}"
        objdir    "../Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

        files
        {
            _dir .. "/**.h",
            _dir .. "/**.cpp",
        }

        includedirs
        {
            "../Include",
        }

        externalincludedirs
        {
            RV_DAYDREAMMATH_DIR,
            _externalInclude,
        }

        warnings "Extra"
        externalwarnings "Off"

        filter "system:windows"
            systemversion "latest"

        filter "action:vs*"
            conformancemode "On"
            buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }
            defines { "NOMINMAX", "WIN32_LEAN_AND_MEAN" }

        filter "configurations:Debug"
            runtime "Debug"
            symbols "on"

        filter "configurations:Release"
            runtime "Release"
            optimize "on"
            symbols "on"
            defines { "NDEBUG" }

        filter {}
end

if os.istarget("windows") then
    BackendProject("ReverieGUI.Win32", "Platform/Win32")
    BackendProject("ReverieGUI.DX11", "Renderer/DX11")
        includedirs { "Renderer/DirectX" }
    BackendProject("ReverieGUI.DX12", "Renderer/DX12")
        includedirs { "Renderer/DirectX" }
end

BackendProject("ReverieGUI.OpenGL", "Renderer/OpenGL")

if RV_VULKAN_INCLUDE_DIR then
    BackendProject("ReverieGUI.Vulkan", "Renderer/Vulkan", RV_VULKAN_INCLUDE_DIR)
end

if RV_LIMINAL_DIR then
    BackendProject("ReverieGUI.Liminal", "Platform/Liminal", path.join(RV_LIMINAL_DIR, "Include"))
end
