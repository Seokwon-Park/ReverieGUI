-- 백엔드마다 StaticLib 하나. 쓰는 쪽은 필요한 것만 링크한다.
-- ReverieGUI의 premake5.lua를 먼저 include해야 한다 (RV_DAYDREAMMATH_DIR).

local function BackendProject(_name, _dir)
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
end
