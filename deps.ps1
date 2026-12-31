$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$commit='deadc2990767dfbda0701e0ab35fdeea653db08f'
if(!(Test-Path build/taglib)){
    git clone --branch v2.3.2 --depth 1 --recursive --shallow-submodules https://github.com/taglib/taglib.git build/taglib
}
if((git -C build/taglib rev-parse HEAD) -ne $commit){throw 'Different TagLib source revision'}
if(!(Test-Path build/tools/cmake/data/bin/cmake.exe)){
    python -m pip install --target build/tools cmake==4.5.2 ninja==1.13.2
}
$cmake="$PSScriptRoot/build/tools/cmake/data/bin/cmake.exe"
$bin="$env:ProgramFiles/Windhawk/Compiler/bin".Replace('\','/')
@"
set(CMAKE_CXX_ARCHIVE_CREATE "<CMAKE_AR> -flavor link /lib /out:<TARGET> <OBJECTS>")
set(CMAKE_CXX_ARCHIVE_FINISH "")
"@ | Set-Content build/llvm-archive.cmake
& $cmake -S build/taglib -B build/tag-build -G Ninja "-DCMAKE_MAKE_PROGRAM=$PSScriptRoot/build/tools/bin/ninja.exe" "-DCMAKE_CXX_COMPILER=$bin/clang++.exe" "-DCMAKE_C_COMPILER=$bin/clang-20.exe" "-DCMAKE_AR=$bin/ld.lld.exe" "-DCMAKE_USER_MAKE_RULES_OVERRIDE=$PSScriptRoot/build/llvm-archive.cmake" '-DCMAKE_CXX_COMPILER_TARGET=x86_64-w64-mingw32' '-DCMAKE_C_COMPILER_TARGET=x86_64-w64-mingw32' '-DCMAKE_CXX_FLAGS=-target x86_64-w64-mingw32' '-DCMAKE_C_FLAGS=-target x86_64-w64-mingw32' -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$PSScriptRoot/build/deps" -DBUILD_TESTING=OFF -DBUILD_BINDINGS=OFF -DWITH_ZLIB=OFF -DWITH_ASF=OFF -DWITH_MOD=OFF -DWITH_DSF=OFF -DWITH_MATROSKA=OFF -DWITH_TRUEAUDIO=OFF -DWITH_SHORTEN=OFF -DWITH_APE=OFF
if ($LASTEXITCODE){throw 'TagLib configuration failed'}
& $cmake --build build/tag-build --parallel 5 --target install
if ($LASTEXITCODE){throw 'TagLib build failed'}
