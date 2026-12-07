# rm .\CMakeCache.txt


function DELETE_FILE{
    param(
        $PATH
    )

    if([System.IO.File]::Exists($PATH)) {
        rm $PATH
    }
}

DELETE_FILE cmake_install.cmake
DELETE_FILE CMakeCache.txt
DELETE_FILE test.sln

Remove-Item * -Recurse -Include *.vcxproj
Remove-Item * -Recurse -Include *.vcxproj.filters
Remove-Item * -Recurse -Include *.vcxproj.user
Remove-Item * -Recurse -Include *.i
Remove-Item -Path "*.dir" -Recurse

if ([System.IO.Directory]::Exists("CMakeFiles") -eq $true) {
    Remove-Item -Path "CMakeFiles" -Recurse
}

if ([System.IO.Directory]::Exists("x64") -eq $true) {
    Remove-Item -Path "x64" -Recurse
}

