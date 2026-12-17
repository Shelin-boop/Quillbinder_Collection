# Hunspell 1.7.6 for the Windows build (Windows 0.100.0, to-do item 125): an overlay port of the project's own, because
# vcpkg's port (packaging/windows/win-vcpkg.sh's pinned commit, and vcpkg's master on 2026-12-03) is at 1.7.5. 1.7.6 brought
# a CMake build of the library alone (no tools, no gettext, no iconv), which this port uses instead of vcpkg's autotools
# route. The result has the same names as before (include/hunspell/, lib/hunspell-1.7.lib); for the static library its
# hunvisapi.h is made to mean "static" without a definition from the program, as vcpkg's port does.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO hunspell/hunspell
    REF "v${VERSION}"
    SHA512 b078c65c9ba0dd0016e1cd36e8e185c8707ec5d979177b91c93dff2ec5190f5cceb09a678580b5098cece8bf7cee4fd09ae4a3500dfe3c95a0a0345511afc433
    HEAD_REF master
)
vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/hunspell)
if(VCPKG_LIBRARY_LINKAGE STREQUAL "static")
    set(_h "${CURRENT_PACKAGES_DIR}/include/hunspell/hunvisapi.h")
    file(READ "${_h}" _t)
    file(WRITE "${_h}" "#ifndef HUNSPELL_STATIC\n#define HUNSPELL_STATIC\n#endif\n${_t}")
endif()
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(
    COMMENT "Hunspell is licensed under LGPL/GPL/MPL tri-license."
    FILE_LIST
        "${SOURCE_PATH}/license.hunspell"
        "${SOURCE_PATH}/license.myspell"
        "${SOURCE_PATH}/COPYING.MPL"
        "${SOURCE_PATH}/COPYING"
        "${SOURCE_PATH}/COPYING.LESSER"
)
