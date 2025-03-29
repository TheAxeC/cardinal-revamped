-- premake5.lua
workspace "Cardinal"
   architecture "x64"
   configurations { "debug", "release", "dist" }
   startproject "cardinal"
   optimize "Full"
   location "../../../build/premake"

   flags
   {
      "MultiProcessorCompile"
   }

bindirloc = "../../../"
outputdir = "%{cfg.buildcfg}-%{cfg.system}-%{cfg.architecture}"

group "core"
   include "cardinal.lua"
    if os.isdir("../../../src/wren") then
        include "wren.lua"
    end
group ""

group "tools"
	include "tests-cardinal.lua"
    if os.isdir("../../../src/wren") then
        include "tests-wren.lua"
    end
group ""