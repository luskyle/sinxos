# rm .\CMakeCache.txt


function delete_file{
    param(
        $file
    )

    if([System.IO.File]::Exists($file)) {
        Remove-Item $file
    }
}

function delete_path{
    param(
        $path
    )

    if([System.IO.Directory]::Exists($path)) {
        Remove-Item -Path $path -Recurse
    }
}

delete_file "cmake_install.cmake"
delete_file "CTestTestfile.cmake"
delete_file "CMakeCache.txt"
delete_file "libpng.sln"
delete_file "png_genfiles.vcxproj"
delete_file "pnglibconf.h"
delete_file "PNGConfigVersion.cmake"

Remove-Item * -Recurse -Include *.vcxproj
Remove-Item * -Recurse -Include *.vcxproj.filters
Remove-Item -Path "*.dir" -Recurse

# delete_path "Release"
delete_path "CMakeFiles"
delete_path "x64"

