cmake_minimum_required(VERSION 3.21)
project(LegendeCoreDll VERSION 1.3.4 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
# prebuilt CommonLibSSE-NG, same as Heartbound and the other SkyrimDiagnosis plugins
set(DIAG "$ENV{SKYRIM_DIAG}" CACHE PATH "")
set(SDK "${DIAG}/DynamicWind-Audit/SDK-Source")
set(PREBUILT "${DIAG}/DynamicWind-Audit/Native-Build")
set(VCPKG_INC "${PREBUILT}/vcpkg_installed/x64-windows-static/include")

add_library(LegendeCore SHARED
 src/Main.cpp src/Game.cpp src/Events.cpp src/Ethos.cpp src/Menu.cpp src/Gestures.cpp src/MenuLegende.cpp src/Suspicion.cpp src/Herald.cpp src/Letters.cpp src/Effects.cpp src/Estates.cpp src/Prisma.cpp src/Drunk.cpp src/Forsworn.cpp src/ModLinks.cpp src/Intimacy.cpp src/Integrations.cpp src/Remarks.cpp src/ShadowMask.cpp src/Contracts.cpp src/Translate.cpp src/Afdi.cpp src/AdventurersGuild.cpp src/IsekaiHero.cpp
 ../core/src/Data.cpp ../core/src/Core.cpp ../core/src/Save.cpp)
target_include_directories(LegendeCore PRIVATE ../core/include "${SDK}/include" "${SDK}/extern/openvr/headers" "${VCPKG_INC}" "${VCPKG_INC}/directxtk")
target_compile_definitions(LegendeCore PRIVATE ENABLE_SKYRIM_SE=1 ENABLE_SKYRIM_AE=1 ENABLE_SKYRIM_VR=1 HAS_SKYRIM_MULTI_TARGETING=1 SKSE_SUPPORT_PATCH_SAFETY=1 SPDLOG_COMPILED_LIB SPDLOG_FMT_EXTERNAL WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(LegendeCore PRIVATE
 "${PREBUILT}/_deps/clib-build/CommonLibSSE.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/spdlog.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/fmt.lib"
 "${PREBUILT}/vcpkg_installed/x64-windows-static/lib/DirectXTK.lib"
 "${SDK}/extern/openvr/lib/win64/openvr_api.lib" advapi32 bcrypt d3d11 d3dcompiler dbghelp dxgi ole32 version)
target_compile_options(LegendeCore PRIVATE /EHsc /utf-8 /W4 /permissive- /Zc:preprocessor /wd4100 /wd4189)
target_link_options(LegendeCore PRIVATE /OPT:REF /OPT:ICF)
