-- Skyrim 1.7 beta of LegendeCore: the same sources against alandtse's CommonLibSSE-NG 22.x (knows 1.7.104 and the
-- format-5 Address Library). Used by tools/build17.ps1, which copies this file into the ignored build17 folder.
set_xmakever('3.0.1')
includes(os.getenv('COMMONLIB_PATH'))

set_project('LegendeCore')
set_version('1.0.0')
set_languages('c++23')
set_toolset('msvc', 'ninja')
add_rules('mode.release')
add_requires('nlohmann_json', 'simpleini')

target('LegendeCore')
    add_deps('commonlibsse-ng')
    add_packages('nlohmann_json', 'simpleini')
    set_symbols('debug')
    add_rules('commonlibsse-ng.plugin', {
        name        = 'LegendeCore',
        author      = 'LencevioX',
        description = 'Legende: reputation, morality and the Book of Legend.'
    })
    local root = os.getenv('LEGENDE_ROOT')
    add_files(root .. '/native/src/*.cpp', root .. '/core/src/*.cpp')
    add_includedirs(root .. '/native/src', root .. '/native/include', root .. '/core/include')
    add_forceincludes(root .. '/native/build17/fmt_compat.h')
    add_cxxflags('/EHsc', '/utf-8', '/permissive-', '/Zc:preprocessor', '/wd4100', '/wd4189', {force = true})
    add_defines('LEGENDE_BUILD17', 'WIN32_LEAN_AND_MEAN', 'NOMINMAX', 'UNICODE', '_UNICODE')
