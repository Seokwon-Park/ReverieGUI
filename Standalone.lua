workspace "ReverieGUI"
    architecture "x64"
    configurations { "Debug", "Release" }
    startproject "ReverieGUI.Example"

include "premake5.lua"
include "Backends"
include "Example"
include "Tests"
