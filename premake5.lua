-- DaydreamMath 위치. 단독 빌드는 이 레포의 서브모듈을 쓴다.
-- 엔진처럼 이미 DaydreamMath가 있는 쪽은 이 파일을 include하기 전에 절대 경로로 정의해서
-- 같은 헤더가 두 벌 섞이지 않게 한다.
--   RV_DAYDREAMMATH_DIR = path.getabsolute("Daydream/Vendor/DaydreamMath")
RV_DAYDREAMMATH_DIR = RV_DAYDREAMMATH_DIR or path.join(_SCRIPT_DIR, "Vendor/DaydreamMath")

if not os.isfile(path.join(RV_DAYDREAMMATH_DIR, "DaydreamMath/Vector2.h")) then
    error("DaydreamMath not found in " .. RV_DAYDREAMMATH_DIR .. ". Run: git submodule update --init")
end

-- Liminal 위치. 정하지 않으면 이 레포 옆의 Liminal 폴더를 쓰고, 없으면 Liminal 백엔드를 뺀다.
-- Liminal 프로젝트를 include하는 것은 워크스페이스의 일이다 (단독 빌드는 Standalone.lua).
RV_LIMINAL_DIR = path.getabsolute(RV_LIMINAL_DIR or path.join(_SCRIPT_DIR, "../Liminal"))
if not os.isfile(path.join(RV_LIMINAL_DIR, "Include/Liminal/Liminal.h")) then
    RV_LIMINAL_DIR = nil
end

-- Vulkan SDK 위치. 정하지 않으면 VULKAN_SDK 환경 변수를 쓰고, 없으면 Vulkan 백엔드를 뺀다. 헤더만 쓴다.
RV_VULKAN_INCLUDE_DIR = nil
local vulkanSdk = RV_VULKAN_SDK_DIR or os.getenv("VULKAN_SDK")
if vulkanSdk then
    for _, name in ipairs { "Include", "include" } do
        if not RV_VULKAN_INCLUDE_DIR and os.isfile(path.join(vulkanSdk, name, "vulkan/vulkan_core.h")) then
            RV_VULKAN_INCLUDE_DIR = path.join(vulkanSdk, name)
        end
    end
end

-- 백엔드도 같은 라이브러리에 넣는다. 정적 라이브러리라 쓰지 않는 백엔드는 실행 파일에 들어가지 않는다.
project "ReverieGUI"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    characterset "Unicode"

    targetdir "Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files
    {
        "Include/**.h",
        "Include/**.inl",
        "Source/**.h",
        "Source/**.inl",
        "Source/**.cpp",
        "Backends/**.h",
        "Backends/**.cpp",
    }

    includedirs
    {
        "Include",
        "Source",
        "Backends/Renderer/DirectX",
    }

    externalincludedirs
    {
        "Vendor",
        RV_DAYDREAMMATH_DIR,
    }

    if RV_VULKAN_INCLUDE_DIR then
        externalincludedirs { RV_VULKAN_INCLUDE_DIR }
    else
        removefiles { "Backends/Renderer/Vulkan/**" }
    end

    if RV_LIMINAL_DIR then
        externalincludedirs { path.join(RV_LIMINAL_DIR, "Include") }
    else
        removefiles { "Backends/Platform/Liminal/**" }
    end

    warnings "Extra"
    externalwarnings "Off"

    filter "system:windows"
        systemversion "latest"
        defines { "RV_PLATFORM_WINDOWS" }

    filter "not system:windows"
        removefiles
        {
            "Backends/Platform/Win32/**",
            "Backends/Renderer/DX11/**",
            "Backends/Renderer/DX12/**",
            "Backends/Renderer/DirectX/**",
        }

    filter "action:vs*"
        multiprocessorcompile "On"
        conformancemode "On"
        buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }
        defines { "_CRT_SECURE_NO_WARNINGS", "NOMINMAX", "WIN32_LEAN_AND_MEAN" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"
        defines { "RV_DEBUG" }

    filter "configurations:Release"
        runtime "Release"
        optimize "on"
        symbols "on"
        defines { "RV_RELEASE", "NDEBUG" }

    filter {}
