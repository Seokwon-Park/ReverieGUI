-- 백엔드마다 StaticLib 하나. 쓰는 쪽은 필요한 것만 링크한다.
-- ReverieGUI의 premake5.lua를 먼저 include해야 한다 (RV_DAYDREAMMATH_DIR).

if os.istarget("windows") then
    project "ReverieGUI.DX11"
        kind "StaticLib"
        language "C++"
        cppdialect "C++20"
        staticruntime "off"
        characterset "Unicode"

        targetdir "../Build/Bin/%{cfg.buildcfg}/%{prj.name}"
        objdir    "../Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

        files
        {
            "Renderer/DX11/**.h",
            "Renderer/DX11/**.cpp",
        }

        includedirs
        {
            "../Include",
        }

        externalincludedirs
        {
            RV_DAYDREAMMATH_DIR,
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
