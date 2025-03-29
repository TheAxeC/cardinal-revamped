project "wren"
   kind "StaticLib"
   language "C"
   cdialect "C99"
   staticruntime "on"

   buildoptions { "-Wvarargs", "-Wall", "-Wno-deprecated-declarations" }

   files 
   {
      "../../../src/wren/**.c",
   }

   includedirs
   {
        "../../../src/wren/",
        "../../../src/include/",
   }

   links
   {
   }

   targetdir ("../../../bin/")
   objdir ("../../../build/premake/" .. outputdir) 

   filter "system:windows"
      systemversion "latest"
   
   filter "system:macosx"
      defines { "_CRT_SECURE_NO_WARNINGS" }
      buildoptions { "-fdeclspec", "-fPIC", "-Wno-format-security" }

   filter "configurations:debug"
      defines { "CRD_DEBUG_BUILD" }
      runtime "Debug"
      symbols "On"
      targetsuffix "-d"

   filter "configurations:release"
      defines { "CRD_RELEASE_BUILD" }
      runtime "Release"
      optimize "On"
      symbols "On"
      targetsuffix "-r"

   filter "configurations:dist"
      defines { "CRD_DIST_BUILD" }
      runtime "Release"
      optimize "On"
      symbols "Off"